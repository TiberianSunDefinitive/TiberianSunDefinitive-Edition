/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure presentation-only clip capture logic: quality presets, timestamp clip naming,
// owned .mp4.part basename validation, CFR pacing with alt-tab pause continuity,
// encoder-overload detector, aspect-preserving resize fit, 3-slot async read-back
// ring state machine, lock-free SPSC stereo audio ring buffer, and MP4 faststart
// (moov-before-mdat) box inspection and chunk-offset relocation.

#pragma once

#include "frameticket.h"
#include "screencaplogic.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace ClipPacing {

inline constexpr std::int64_t HNS_PER_SECOND = 10000000ll;
inline constexpr std::int64_t NS_PER_SECOND = 1000000000ll;
inline constexpr std::int64_t NS_PER_HNS = 100ll;
inline constexpr std::uint64_t MIN_FREE_DISK_BYTES = 500ull * 1024ull * 1024ull;
inline constexpr int DEFAULT_MAX_DURATION_SEC = 300;
inline constexpr int READBACK_SLOT_COUNT = 3;
inline constexpr std::size_t MAX_CPU_FRAME_QUEUE = 4;

enum ClipQuality : int {
	CLIP_QUALITY_720P30 = 0,
	CLIP_QUALITY_1080P30 = 1,
	CLIP_QUALITY_1080P60 = 2,
	CLIP_QUALITY_COUNT = 3,
};

struct QualitySpec
{
	int Width = 1920;
	int Height = 1080;
	int Fps = 30;
	int VideoBitrate = 10000000;
	int AudioBitrate = 160000;
	char const * Label = "1080p 30 FPS";
};

inline QualitySpec Get_Quality_Spec(int quality)
{
	switch (quality) {
		case CLIP_QUALITY_720P30:
			return {1280, 720, 30, 5000000, 160000, "720p 30 FPS"};
		case CLIP_QUALITY_1080P60:
			return {1920, 1080, 60, 16000000, 160000, "1080p 60 FPS"};
		case CLIP_QUALITY_1080P30:
		default:
			return {1920, 1080, 30, 10000000, 160000, "1080p 30 FPS"};
	}
}

inline int Default_Quality(bool has_hardware_encoder)
{
	return(has_hardware_encoder ? CLIP_QUALITY_1080P30 : CLIP_QUALITY_720P30);
}

inline std::string Format_Clip_Timestamp_Name(ScreenCapLogic::Timestamp const & ts, int collision_index = 0)
{
	char buffer[64];
	if (collision_index <= 0) {
		std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d_%02d-%02d-%02d.mp4",
			ts.Year, ts.Month, ts.Day, ts.Hour, ts.Minute, ts.Second);
	} else {
		std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d_%02d-%02d-%02d_%02d.mp4",
			ts.Year, ts.Month, ts.Day, ts.Hour, ts.Minute, ts.Second, collision_index);
	}
	return(std::string(buffer));
}

template <typename TakenFn>
inline std::string Pick_Clip_Timestamp_Name(ScreenCapLogic::Timestamp const & ts, TakenFn && is_taken, int max_attempts = 1000)
{
	for (int attempt = 0; attempt < max_attempts; ++attempt) {
		std::string candidate = Format_Clip_Timestamp_Name(ts, attempt);
		if (!is_taken(candidate)) {
			return(candidate);
		}
	}
	return(std::string());
}

inline std::string Part_Path_For(std::string const & mp4_path)
{
	return(mp4_path + ".part");
}

// Validates that an entry recorded in the orphan manifest is strictly a bare .mp4.part basename
// with no path separators, drive prefixes, or parent-directory segments.
inline bool Is_Safe_Owned_Part_Basename(std::string const & name)
{
	constexpr char const suffix[] = ".mp4.part";
	constexpr std::size_t suffix_len = sizeof(suffix) - 1;
	if (name.size() <= suffix_len) {
		return(false);
	}
	if (name.compare(name.size() - suffix_len, suffix_len, suffix) != 0) {
		return(false);
	}
	for (char c : name) {
		if (c == '/' || c == '\\' || c == ':' || c == '\r' || c == '\n' || c == '\0') {
			return(false);
		}
	}
	if (name.find("..") != std::string::npos) {
		return(false);
	}
	return(true);
}

inline std::string Format_Recording_Clock(std::int64_t elapsed_ms)
{
	if (elapsed_ms < 0) {
		elapsed_ms = 0;
	}
	std::int64_t const total_sec = elapsed_ms / 1000ll;
	std::int64_t const mins = total_sec / 60ll;
	std::int64_t const secs = total_sec % 60ll;
	char buf[32];
	std::snprintf(buf, sizeof(buf), "%02lld:%02lld", static_cast<long long>(mins), static_cast<long long>(secs));
	return(std::string(buf));
}

// Aspect-preserving destination rectangle inside fixed encoder dimensions (letterbox/pillarbox).
struct FitRect
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
};

inline FitRect Compute_Aspect_Fit(int src_w, int src_h, int dst_w, int dst_h)
{
	if (src_w <= 0 || src_h <= 0 || dst_w <= 0 || dst_h <= 0) {
		return {};
	}
	double const src_aspect = static_cast<double>(src_w) / static_cast<double>(src_h);
	double const dst_aspect = static_cast<double>(dst_w) / static_cast<double>(dst_h);
	int out_w = dst_w;
	int out_h = dst_h;
	if (src_aspect > dst_aspect + 1e-6) {
		out_w = dst_w;
		out_h = std::clamp(static_cast<int>(std::lround(static_cast<double>(dst_w) / src_aspect)), 2, dst_h);
	} else if (src_aspect < dst_aspect - 1e-6) {
		out_h = dst_h;
		out_w = std::clamp(static_cast<int>(std::lround(static_cast<double>(dst_h) * src_aspect)), 2, dst_w);
	}
	// Keep even boundaries so 4:2:0 chroma pairs align cleanly with letterbox edges.
	out_w &= ~1;
	out_h &= ~1;
	if (out_w < 2) out_w = 2;
	if (out_h < 2) out_h = 2;
	int const x = ((dst_w - out_w) / 2) & ~1;
	int const y = ((dst_h - out_h) / 2) & ~1;
	return {x, y, out_w, out_h};
}

// Constant-frame-rate capture pacer with alt-tab / minimize pause continuity.
struct CfrPacer
{
	std::int64_t StartNs = 0;
	std::int64_t PausedTotalNs = 0;
	std::int64_t PauseStartNs = 0;
	std::int64_t NextCaptureIndex = 0;
	int Fps = 30;
	int MaxDurationSec = DEFAULT_MAX_DURATION_SEC;
	bool Active = false;
	bool Paused = false;

	void Begin(std::int64_t now_ns, int fps, int max_duration_sec = DEFAULT_MAX_DURATION_SEC)
	{
		StartNs = now_ns;
		PausedTotalNs = 0;
		PauseStartNs = 0;
		NextCaptureIndex = 0;
		Fps = std::max(1, fps);
		MaxDurationSec = std::max(1, max_duration_sec);
		Active = true;
		Paused = false;
	}

	void Reset(void)
	{
		Active = false;
		Paused = false;
		StartNs = 0;
		PausedTotalNs = 0;
		PauseStartNs = 0;
		NextCaptureIndex = 0;
	}

	void Pause(std::int64_t now_ns)
	{
		if (!Active || Paused) {
			return;
		}
		Paused = true;
		PauseStartNs = now_ns;
	}

	void Resume(std::int64_t now_ns)
	{
		if (!Active || !Paused) {
			return;
		}
		if (now_ns > PauseStartNs) {
			PausedTotalNs += (now_ns - PauseStartNs);
		}
		Paused = false;
		// Snap NextCaptureIndex so resuming after a long pause never triggers a burst catch-up.
		std::int64_t const elapsed = Elapsed_Ns(now_ns);
		std::int64_t const slot = (elapsed * Fps) / NS_PER_SECOND;
		if (slot > NextCaptureIndex) {
			NextCaptureIndex = slot;
		}
	}

	std::int64_t Elapsed_Ns(std::int64_t now_ns) const
	{
		if (!Active) {
			return(0);
		}
		std::int64_t const ref = Paused ? PauseStartNs : now_ns;
		std::int64_t const dt = ref - StartNs - PausedTotalNs;
		return(dt > 0 ? dt : 0);
	}

	std::int64_t Elapsed_Hns(std::int64_t now_ns) const
	{
		return(Elapsed_Ns(now_ns) / NS_PER_HNS);
	}

	std::int64_t Frame_Pts_Hns(std::int64_t frame_index) const
	{
		return((frame_index * HNS_PER_SECOND) / static_cast<std::int64_t>(Fps));
	}

	std::int64_t Frame_Duration_Hns(std::int64_t frame_index) const
	{
		return(Frame_Pts_Hns(frame_index + 1) - Frame_Pts_Hns(frame_index));
	}

	bool Max_Duration_Reached(std::int64_t now_ns) const
	{
		if (!Active) {
			return(false);
		}
		return(Elapsed_Ns(now_ns) >= static_cast<std::int64_t>(MaxDurationSec) * NS_PER_SECOND);
	}

	// Returns true when the next capture frame is due; outputs the scheduled CFR capture PTS in 100ns ticks.
	bool Poll_Capture_Due(std::int64_t now_ns, std::int64_t & out_pts_hns)
	{
		out_pts_hns = 0;
		if (!Active || Paused) {
			return(false);
		}
		std::int64_t const elapsed_ns = Elapsed_Ns(now_ns);
		std::int64_t const due_ns = (NextCaptureIndex * NS_PER_SECOND) / static_cast<std::int64_t>(Fps);
		if (elapsed_ns < due_ns) {
			return(false);
		}
		std::int64_t const current_slot = (elapsed_ns * static_cast<std::int64_t>(Fps)) / NS_PER_SECOND;
		std::int64_t const chosen = std::max(NextCaptureIndex, current_slot);
		out_pts_hns = Frame_Pts_Hns(chosen);
		NextCaptureIndex = chosen + 1;
		return(true);
	}
};

// Detects sustained encoder overload (>30% dropped frames for 5 consecutive 1-second buckets),
// firing at most once per recording session.
struct OverloadDetector
{
	static constexpr int CONSECUTIVE_SECONDS = 5;
	static constexpr double DROP_RATIO_THRESHOLD = 0.30;

	std::int64_t BucketStartNs = 0;
	bool BucketStarted = false;
	std::uint32_t BucketTotal = 0;
	std::uint32_t BucketDropped = 0;
	int ConsecutiveBad = 0;
	bool Warned = false;

	void Reset(void)
	{
		BucketStartNs = 0;
		BucketStarted = false;
		BucketTotal = 0;
		BucketDropped = 0;
		ConsecutiveBad = 0;
		Warned = false;
	}

	// Returns true on the single transition where sustained overload is first detected.
	bool Record_Frame(std::int64_t now_ns, bool dropped)
	{
		if (Warned) {
			return(false);
		}
		if (!BucketStarted) {
			BucketStarted = true;
			BucketStartNs = now_ns;
		}
		while (now_ns - BucketStartNs >= NS_PER_SECOND) {
			if (BucketTotal > 0) {
				double const ratio = static_cast<double>(BucketDropped) / static_cast<double>(BucketTotal);
				if (ratio > DROP_RATIO_THRESHOLD) {
					ConsecutiveBad++;
					if (ConsecutiveBad >= CONSECUTIVE_SECONDS) {
						Warned = true;
						return(true);
					}
				} else {
					ConsecutiveBad = 0;
				}
			} else {
				ConsecutiveBad = 0;
			}
			BucketStartNs += NS_PER_SECOND;
			BucketTotal = 0;
			BucketDropped = 0;
		}
		BucketTotal++;
		if (dropped) {
			BucketDropped++;
		}
		return(false);
	}
};

// 3-slot zero-stall async GPU read-back ring state machine.
struct ReadbackSlotRing
{
	enum class SlotState { Free, Pending };

	struct Slot
	{
		SlotState State = SlotState::Free;
		std::uint32_t ReadyTicket = 0;
		std::int64_t PtsHns = 0;
		std::uint64_t Sequence = 0;
	};

	Slot Slots[READBACK_SLOT_COUNT] = {};
	int NextCursor = 0;
	std::uint64_t NextSeq = 1;

	void Reset(void)
	{
		for (Slot & s : Slots) {
			s = {};
		}
		NextCursor = 0;
		NextSeq = 1;
	}

	int Acquire_Free(void)
	{
		for (int i = 0; i < READBACK_SLOT_COUNT; ++i) {
			int const idx = (NextCursor + i) % READBACK_SLOT_COUNT;
			if (Slots[idx].State == SlotState::Free) {
				NextCursor = (idx + 1) % READBACK_SLOT_COUNT;
				return(idx);
			}
		}
		return(-1);
	}

	void Mark_Pending(int idx, std::uint32_t ready_ticket, std::int64_t pts_hns)
	{
		if (idx < 0 || idx >= READBACK_SLOT_COUNT) {
			return;
		}
		Slots[idx].State = SlotState::Pending;
		Slots[idx].ReadyTicket = ready_ticket;
		Slots[idx].PtsHns = pts_hns;
		Slots[idx].Sequence = NextSeq++;
	}

	// Calls fn(slot_idx, pts_hns) in submission sequence order for every slot whose GPU ticket retired.
	template <typename Fn>
	int Poll_Completed(std::uint32_t completed_frame, Fn && fn)
	{
		int ready_indices[READBACK_SLOT_COUNT];
		int count = 0;
		for (int i = 0; i < READBACK_SLOT_COUNT; ++i) {
			if (Slots[i].State == SlotState::Pending && FrameTicket::Reached(completed_frame, Slots[i].ReadyTicket)) {
				ready_indices[count++] = i;
			}
		}
		for (int i = 0; i < count; ++i) {
			for (int j = i + 1; j < count; ++j) {
				if (Slots[ready_indices[j]].Sequence < Slots[ready_indices[i]].Sequence) {
					std::swap(ready_indices[i], ready_indices[j]);
				}
			}
		}
		for (int i = 0; i < count; ++i) {
			int const idx = ready_indices[i];
			std::int64_t const pts = Slots[idx].PtsHns;
			Slots[idx].State = SlotState::Free;
			Slots[idx].ReadyTicket = 0;
			Slots[idx].PtsHns = 0;
			fn(idx, pts);
		}
		return(count);
	}

	void Discard_In_Flight(void)
	{
		for (Slot & s : Slots) {
			s.State = SlotState::Free;
			s.ReadyTicket = 0;
			s.PtsHns = 0;
		}
	}

	int Pending_Count(void) const
	{
		int count = 0;
		for (Slot const & s : Slots) {
			if (s.State == SlotState::Pending) {
				count++;
			}
		}
		return(count);
	}
};

// Lock-free single-producer single-consumer float32 ring buffer for tapping the internal audio mixer.
// Allocates zero memory until Allocate() is called, and drops excess samples rather than blocking the audio callback.
class AudioRingBuffer
{
	public:
		void Allocate(std::size_t power_of_two_samples = (1u << 18))
		{
			std::size_t cap = 1024;
			while (cap < power_of_two_samples) {
				cap <<= 1;
			}
			Buffer.assign(cap, 0.0f);
			Mask = cap - 1;
			WritePos.store(0, std::memory_order_relaxed);
			ReadPos.store(0, std::memory_order_relaxed);
		}

		void Release(void)
		{
			WritePos.store(0, std::memory_order_relaxed);
			ReadPos.store(0, std::memory_order_relaxed);
			Mask = 0;
			Buffer.clear();
			Buffer.shrink_to_fit();
		}

		std::size_t Capacity(void) const { return(Buffer.size()); }

		std::size_t Available_Read(void) const
		{
			if (Buffer.empty()) {
				return(0);
			}
			std::size_t const w = WritePos.load(std::memory_order_acquire);
			std::size_t const r = ReadPos.load(std::memory_order_acquire);
			return(w - r);
		}

		// Audio thread (single producer): lock-free, allocation-free memcpy only.
		std::size_t Push(float const * samples, std::size_t sample_count)
		{
			if (samples == nullptr || sample_count == 0 || Buffer.empty()) {
				return(0);
			}
			std::size_t const cap = Buffer.size();
			std::size_t const w = WritePos.load(std::memory_order_relaxed);
			std::size_t const r = ReadPos.load(std::memory_order_acquire);
			std::size_t const free_space = cap - (w - r);
			std::size_t const to_write = std::min(sample_count, free_space);
			if (to_write == 0) {
				return(0);
			}
			std::size_t const first_idx = w & Mask;
			std::size_t const first_part = std::min(to_write, cap - first_idx);
			std::memcpy(Buffer.data() + first_idx, samples, first_part * sizeof(float));
			if (to_write > first_part) {
				std::memcpy(Buffer.data(), samples + first_part, (to_write - first_part) * sizeof(float));
			}
			WritePos.store(w + to_write, std::memory_order_release);
			return(to_write);
		}

		// Encoder thread (single consumer): converts clamped float32 [-1, 1] to int16 PCM.
		std::size_t Pop_S16(std::int16_t * dst, std::size_t max_samples)
		{
			if (dst == nullptr || max_samples == 0 || Buffer.empty()) {
				return(0);
			}
			std::size_t const cap = Buffer.size();
			std::size_t const r = ReadPos.load(std::memory_order_relaxed);
			std::size_t const w = WritePos.load(std::memory_order_acquire);
			std::size_t const avail = w - r;
			std::size_t const to_read = std::min(max_samples, avail);
			if (to_read == 0) {
				return(0);
			}
			for (std::size_t i = 0; i < to_read; ++i) {
				float const v = std::clamp(Buffer[(r + i) & Mask], -1.0f, 1.0f);
				int const scaled = static_cast<int>(std::lround(v * 32767.0f));
				dst[i] = static_cast<std::int16_t>(std::clamp(scaled, -32768, 32767));
			}
			ReadPos.store(r + to_read, std::memory_order_release);
			return(to_read);
		}

		// Encoder thread (single consumer): drops all buffered samples (e.g. on pause/resume).
		void Discard_All(void)
		{
			std::size_t const w = WritePos.load(std::memory_order_acquire);
			ReadPos.store(w, std::memory_order_release);
		}

	private:
		std::vector<float> Buffer;
		std::size_t Mask = 0;
		std::atomic<std::size_t> WritePos{0};
		std::atomic<std::size_t> ReadPos{0};
};

// Pure ISO BMFF / MP4 box inspection and faststart (moov before mdat) relocation.
struct Mp4BoxInfo
{
	std::uint64_t Offset = 0;
	std::uint64_t Size = 0;
	std::uint32_t HeaderSize = 0;
	char Type[5] = {};
};

struct Mp4LayoutInfo
{
	bool Valid = false;
	bool HasFtyp = false;
	bool HasMoov = false;
	bool HasMdat = false;
	bool MoovBeforeMdat = false;
	bool HasAvc1 = false;
	bool HasMp4a = false;
	std::uint64_t MoovOffset = 0;
	std::uint64_t MoovSize = 0;
	std::uint64_t MdatOffset = 0;
	std::uint64_t MdatSize = 0;
};

namespace Detail {

inline std::uint32_t Read_BE32(std::uint8_t const * p)
{
	return((static_cast<std::uint32_t>(p[0]) << 24)
		| (static_cast<std::uint32_t>(p[1]) << 16)
		| (static_cast<std::uint32_t>(p[2]) << 8)
		| static_cast<std::uint32_t>(p[3]));
}

inline std::uint64_t Read_BE64(std::uint8_t const * p)
{
	return((static_cast<std::uint64_t>(Read_BE32(p)) << 32) | static_cast<std::uint64_t>(Read_BE32(p + 4)));
}

inline void Write_BE32(std::uint8_t * p, std::uint32_t v)
{
	p[0] = static_cast<std::uint8_t>((v >> 24) & 0xFFu);
	p[1] = static_cast<std::uint8_t>((v >> 16) & 0xFFu);
	p[2] = static_cast<std::uint8_t>((v >> 8) & 0xFFu);
	p[3] = static_cast<std::uint8_t>(v & 0xFFu);
}

inline void Write_BE64(std::uint8_t * p, std::uint64_t v)
{
	Write_BE32(p, static_cast<std::uint32_t>(v >> 32));
	Write_BE32(p + 4, static_cast<std::uint32_t>(v & 0xFFFFFFFFull));
}

inline bool Type_Is(char const * type, char const * fourcc)
{
	return(std::memcmp(type, fourcc, 4) == 0);
}

inline bool Is_Container_Box(char const * type)
{
	return(Type_Is(type, "moov") || Type_Is(type, "trak") || Type_Is(type, "mdia")
		|| Type_Is(type, "minf") || Type_Is(type, "stbl") || Type_Is(type, "edts")
		|| Type_Is(type, "dinf") || Type_Is(type, "udta"));
}

inline bool Scan_Moov_Codecs(std::uint8_t const * data, std::size_t size, bool & has_avc1, bool & has_mp4a)
{
	std::size_t pos = 0;
	while (pos + 8 <= size) {
		std::uint64_t box_size = Read_BE32(data + pos);
		std::uint32_t hdr = 8;
		char const * type = reinterpret_cast<char const *>(data + pos + 4);
		if (box_size == 1) {
			if (pos + 16 > size) return(false);
			box_size = Read_BE64(data + pos + 8);
			hdr = 16;
		} else if (box_size == 0) {
			box_size = size - pos;
		}
		if (box_size < hdr || pos + box_size > size) {
			return(false);
		}
		if (Type_Is(type, "avc1")) {
			has_avc1 = true;
		} else if (Type_Is(type, "mp4a")) {
			has_mp4a = true;
		} else if (Type_Is(type, "stsd")) {
			// FullBox (4 bytes) + entry_count (4 bytes) followed by sample entry boxes.
			if (box_size > hdr + 8) {
				Scan_Moov_Codecs(data + pos + hdr + 8, static_cast<std::size_t>(box_size - hdr - 8), has_avc1, has_mp4a);
			}
		} else if (Is_Container_Box(type)) {
			Scan_Moov_Codecs(data + pos + hdr, static_cast<std::size_t>(box_size - hdr), has_avc1, has_mp4a);
		}
		pos += static_cast<std::size_t>(box_size);
	}
	return(true);
}

inline bool Patch_Moov_Chunk_Offsets(std::uint8_t * data, std::size_t size, std::uint64_t shift_start, std::uint64_t shift_end, std::uint64_t delta)
{
	std::size_t pos = 0;
	while (pos + 8 <= size) {
		std::uint64_t box_size = Read_BE32(data + pos);
		std::uint32_t hdr = 8;
		char const * type = reinterpret_cast<char const *>(data + pos + 4);
		if (box_size == 1) {
			if (pos + 16 > size) return(false);
			box_size = Read_BE64(data + pos + 8);
			hdr = 16;
		} else if (box_size == 0) {
			box_size = size - pos;
		}
		if (box_size < hdr || pos + box_size > size) {
			return(false);
		}
		if (Type_Is(type, "stco")) {
			if (box_size < hdr + 8) return(false);
			std::uint32_t const count = Read_BE32(data + pos + hdr + 4);
			if (hdr + 8ull + static_cast<std::uint64_t>(count) * 4ull > box_size) return(false);
			for (std::uint32_t i = 0; i < count; ++i) {
				std::uint8_t * entry = data + pos + hdr + 8 + static_cast<std::size_t>(i) * 4u;
				std::uint64_t const off = Read_BE32(entry);
				if (off >= shift_start && off < shift_end) {
					std::uint64_t const shifted = off + delta;
					if (shifted > 0xFFFFFFFFull) {
						return(false);
					}
					Write_BE32(entry, static_cast<std::uint32_t>(shifted));
				}
			}
		} else if (Type_Is(type, "co64")) {
			if (box_size < hdr + 8) return(false);
			std::uint32_t const count = Read_BE32(data + pos + hdr + 4);
			if (hdr + 8ull + static_cast<std::uint64_t>(count) * 8ull > box_size) return(false);
			for (std::uint32_t i = 0; i < count; ++i) {
				std::uint8_t * entry = data + pos + hdr + 8 + static_cast<std::size_t>(i) * 8u;
				std::uint64_t const off = Read_BE64(entry);
				if (off >= shift_start && off < shift_end) {
					Write_BE64(entry, off + delta);
				}
			}
		} else if (Is_Container_Box(type)) {
			if (!Patch_Moov_Chunk_Offsets(data + pos + hdr, static_cast<std::size_t>(box_size - hdr), shift_start, shift_end, delta)) {
				return(false);
			}
		}
		pos += static_cast<std::size_t>(box_size);
	}
	return(true);
}

}	// namespace Detail

inline Mp4LayoutInfo Inspect_Mp4_Memory(std::uint8_t const * data, std::size_t size)
{
	Mp4LayoutInfo info;
	if (data == nullptr || size < 16) {
		return(info);
	}
	std::size_t pos = 0;
	while (pos + 8 <= size) {
		std::uint64_t box_size = Detail::Read_BE32(data + pos);
		std::uint32_t hdr = 8;
		char const * type = reinterpret_cast<char const *>(data + pos + 4);
		if (box_size == 1) {
			if (pos + 16 > size) return(Mp4LayoutInfo{});
			box_size = Detail::Read_BE64(data + pos + 8);
			hdr = 16;
		} else if (box_size == 0) {
			box_size = size - pos;
		}
		if (box_size < hdr || pos + box_size > size) {
			return(Mp4LayoutInfo{});
		}
		if (Detail::Type_Is(type, "ftyp")) {
			info.HasFtyp = true;
		} else if (Detail::Type_Is(type, "moov") && !info.HasMoov) {
			info.HasMoov = true;
			info.MoovOffset = pos;
			info.MoovSize = box_size;
			Detail::Scan_Moov_Codecs(data + pos + hdr, static_cast<std::size_t>(box_size - hdr), info.HasAvc1, info.HasMp4a);
		} else if (Detail::Type_Is(type, "mdat") && !info.HasMdat) {
			info.HasMdat = true;
			info.MdatOffset = pos;
			info.MdatSize = box_size;
		}
		pos += static_cast<std::size_t>(box_size);
	}
	info.Valid = (pos == size) && info.HasFtyp && info.HasMoov && info.HasMdat;
	info.MoovBeforeMdat = info.Valid && (info.MoovOffset < info.MdatOffset);
	return(info);
}

// Moves a trailing moov box immediately ahead of mdat in memory and patches stco/co64 offsets.
inline bool Relocate_Moov_In_Memory(std::vector<std::uint8_t> const & in_bytes, std::vector<std::uint8_t> & out_bytes)
{
	Mp4LayoutInfo const info = Inspect_Mp4_Memory(in_bytes.data(), in_bytes.size());
	if (!info.Valid) {
		return(false);
	}
	if (info.MoovBeforeMdat) {
		out_bytes = in_bytes;
		return(true);
	}
	std::vector<std::uint8_t> moov(
		in_bytes.begin() + static_cast<std::ptrdiff_t>(info.MoovOffset),
		in_bytes.begin() + static_cast<std::ptrdiff_t>(info.MoovOffset + info.MoovSize));
	if (!Detail::Patch_Moov_Chunk_Offsets(moov.data(), moov.size(), info.MdatOffset, info.MoovOffset, info.MoovSize)) {
		return(false);
	}
	out_bytes.clear();
	out_bytes.reserve(in_bytes.size());
	out_bytes.insert(out_bytes.end(), in_bytes.begin(), in_bytes.begin() + static_cast<std::ptrdiff_t>(info.MdatOffset));
	out_bytes.insert(out_bytes.end(), moov.begin(), moov.end());
	out_bytes.insert(out_bytes.end(),
		in_bytes.begin() + static_cast<std::ptrdiff_t>(info.MdatOffset),
		in_bytes.begin() + static_cast<std::ptrdiff_t>(info.MoovOffset));
	out_bytes.insert(out_bytes.end(),
		in_bytes.begin() + static_cast<std::ptrdiff_t>(info.MoovOffset + info.MoovSize),
		in_bytes.end());
	return(out_bytes.size() == in_bytes.size());
}

inline Mp4LayoutInfo Inspect_Mp4_File(char const * path)
{
	Mp4LayoutInfo info;
	if (path == nullptr || path[0] == '\0') {
		return(info);
	}
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		return(info);
	}
	std::uint64_t const total = static_cast<std::uint64_t>(file.tellg());
	if (total < 16) {
		return(info);
	}
	file.seekg(0, std::ios::beg);
	std::uint64_t pos = 0;
	while (pos + 8 <= total) {
		std::uint8_t hdr_buf[16] = {};
		file.seekg(static_cast<std::streamoff>(pos), std::ios::beg);
		if (!file.read(reinterpret_cast<char *>(hdr_buf), 8)) {
			return(Mp4LayoutInfo{});
		}
		std::uint64_t box_size = Detail::Read_BE32(hdr_buf);
		std::uint32_t hdr = 8;
		char const * type = reinterpret_cast<char const *>(hdr_buf + 4);
		if (box_size == 1) {
			if (pos + 16 > total || !file.read(reinterpret_cast<char *>(hdr_buf + 8), 8)) {
				return(Mp4LayoutInfo{});
			}
			box_size = Detail::Read_BE64(hdr_buf + 8);
			hdr = 16;
		} else if (box_size == 0) {
			box_size = total - pos;
		}
		if (box_size < hdr || pos + box_size > total) {
			return(Mp4LayoutInfo{});
		}
		if (Detail::Type_Is(type, "ftyp")) {
			info.HasFtyp = true;
		} else if (Detail::Type_Is(type, "moov") && !info.HasMoov) {
			info.HasMoov = true;
			info.MoovOffset = pos;
			info.MoovSize = box_size;
			if (box_size <= 32ull * 1024ull * 1024ull) {
				std::vector<std::uint8_t> moov_payload(static_cast<std::size_t>(box_size - hdr));
				file.seekg(static_cast<std::streamoff>(pos + hdr), std::ios::beg);
				if (file.read(reinterpret_cast<char *>(moov_payload.data()), static_cast<std::streamsize>(moov_payload.size()))) {
					Detail::Scan_Moov_Codecs(moov_payload.data(), moov_payload.size(), info.HasAvc1, info.HasMp4a);
				}
			}
		} else if (Detail::Type_Is(type, "mdat") && !info.HasMdat) {
			info.HasMdat = true;
			info.MdatOffset = pos;
			info.MdatSize = box_size;
		}
		pos += box_size;
	}
	info.Valid = (pos == total) && info.HasFtyp && info.HasMoov && info.HasMdat;
	info.MoovBeforeMdat = info.Valid && (info.MoovOffset < info.MdatOffset);
	return(info);
}

}	// namespace ClipPacing
