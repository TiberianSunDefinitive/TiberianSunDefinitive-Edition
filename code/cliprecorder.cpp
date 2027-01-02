/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "cliprecorder.h"
#include "perfmon.h"

#include "_map.h"
#include "_rules.h"
#include "audioengine.h"
#include "bgfxbackend.h"
#include "clipencoder.h"
#include "clippacing.h"
#include "clipring.h"
#include "conquer.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "gpupost.h"
#include "houstype.h"
#include "imagefile.h"
#include "movies.h"
#include "options.h"
#include "previewfilm.h"
#include "screencaplogic.h"
#include "session.h"
#include "shellholo.h"
#include "shellscreen.h"
#include "spawner.h"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr int CLIP_MESSAGE_ID = 0x434C4950;
constexpr std::size_t AUDIO_CHUNK_FRAMES = 960; // 20 ms at 48 kHz
constexpr int ROLLING_UNBOUNDED_DURATION_SEC = 24 * 60 * 60;

enum class CaptureMode {
	Idle,
	LiveRecord,
	RollingBuffer,
};

struct PendingVideoFrame
{
	std::vector<std::uint8_t> Nv12;
	std::int64_t PtsHns = 0;
};

struct ClipRecorderState
{
	std::mutex Lock;
	std::condition_variable Cv;
	std::condition_variable DoneCv;
	std::condition_variable SaveDoneCv;

	CaptureMode Mode = CaptureMode::Idle;
	bool StopRequested = false;
	bool DeviceLostStop = false;
	bool Focused = true;
	bool Minimized = false;
	bool BenchmarkHookAllowed = false;
	bool AudioTapActive = false;
	bool BufferFailedPermanently = false;

	int EncQuality = -1;
	int EncW = 1920;
	int EncH = 1080;
	int EncFps = 30;
	int EncVideoBitrate = 10000000;
	int EncAudioBitrate = 160000;
	bool IncludeAudio = false;
	int BufferWindowSec = 0;
	std::string OutputPath;
	std::string ShortName;
	std::string ClipsDir;

	ClipPacing::CfrPacer Pacer;
	ClipPacing::OverloadDetector Overload;
	ClipPacing::AudioRingBuffer AudioRing;
	std::deque<PendingVideoFrame> FrameQueue;
	std::deque<std::string> PendingMessages;

	std::atomic<bool> PausedAtomic{false};
	bool WorkerRunning = false;
	std::thread Worker;

	// Rolling buffer active encoder pointer (guarded by RingEncPtrLock so Shift+F10 snapshots safely).
	std::mutex RingEncPtrLock;
	ClipRing::LiveRingEncoder * ActiveRingEncoder = nullptr;

	// Dedicated async remux save thread for Shift+F10 so saving never stalls gameplay or drops rolling packets.
	bool SaveInFlight = false;
	bool SaveJoinPending = false;
	std::thread SaveWorker;

	// Bench-only frame-time accumulator for apples-to-apples recording vs idle overhead logging.
	std::int64_t BenchLastNs = 0;
	std::vector<double> BenchIdleMs;
	std::vector<double> BenchRecMs;
};

ClipRecorderState _Clip;

std::int64_t Now_Steady_Ns(void)
{
	return(std::chrono::duration_cast<std::chrono::nanoseconds>(
		std::chrono::steady_clock::now().time_since_epoch()).count());
}

bool Shot_Harness_Active(void)
{
	return(Shell_Shot_Folder() != nullptr || Holo_Shot_Folder() != nullptr || PreviewFilm::Running);
}

bool Clip_Recording_Allowed_Locked(void)
{
	if (_Clip.BenchmarkHookAllowed) {
		return(true);
	}
	return(!Spawner_Background()
		&& Spawner_Benchmark_Frames() <= 0
		&& !Spawner_Frame_Checksum()
		&& !Shot_Harness_Active());
}

void Queue_Message_Locked(std::string msg)
{
	if (msg.empty()) {
		return;
	}
	DebugString("ClipCapture: %s\n", msg.c_str());
	if (_Clip.PendingMessages.size() < 8) {
		_Clip.PendingMessages.push_back(std::move(msg));
	}
}

void Show_Clip_Message(std::string const & msg)
{
	if (msg.empty()) {
		return;
	}
	if (!ScenarioActive || Rule == NULL || Shell_Screen_Is_Open() || Movie_Is_Playing()) {
		return;
	}
	int const scheme = (PlayerPtr != NULL) ? PlayerPtr->Scheme : 0;
	Session.Messages.Add_Message(NULL, CLIP_MESSAGE_ID, msg.c_str(), scheme,
		TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), TICKS_PER_SECOND * 4);
	Map.Flag_To_Redraw();
}

int Resolve_Clip_Quality(void)
{
	int quality = CaptureOptions.ClipQuality;
	if (quality < 0 || quality >= ClipPacing::CLIP_QUALITY_COUNT) {
		quality = ClipPacing::Default_Quality(ClipEncoder_Probe_Hardware_H264());
	}
	return(quality);
}

bool Pick_Output_Clip_Path(std::string & out_clips_dir, std::string & out_full_path, std::string & out_short_name, std::string & out_error)
{
	out_clips_dir = ClipCapture_Folder_Path();
	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::path(out_clips_dir), ec);
	if (ec || !std::filesystem::is_directory(std::filesystem::path(out_clips_dir), ec)) {
		out_error = "Could not create Clips folder.";
		return(false);
	}
	if (!ClipEncoder_Check_Disk_Space(out_clips_dir.c_str(), ClipPacing::MIN_FREE_DISK_BYTES)) {
		out_error = "Not enough free disk space.";
		return(false);
	}
	ScreenCapLogic::Timestamp const ts = Image_Current_Local_Timestamp();
	out_short_name = ClipPacing::Pick_Clip_Timestamp_Name(ts, [&](std::string const & candidate) {
		std::string const rel = std::string("Clips\\") + candidate;
		out_full_path = User_File_Write_Name(rel.c_str());
		std::string const part = ClipPacing::Part_Path_For(out_full_path);
		return(GetFileAttributesA(out_full_path.c_str()) != INVALID_FILE_ATTRIBUTES
			|| GetFileAttributesA(part.c_str()) != INVALID_FILE_ATTRIBUTES);
	});
	if (out_short_name.empty()) {
		out_error = "Could not pick output filename.";
		return(false);
	}
	return(true);
}

// Audio callback (real-time audio thread): pure lock-free copy into SPSC ring buffer.
void Clip_Audio_Tap_Callback(float const * interleaved, uint32_t frame_count, uint32_t sample_rate, uint32_t channels, void * user_data)
{
	if (interleaved == nullptr || frame_count == 0 || channels != AudioEngine::ENGINE_CHANNELS || sample_rate != AudioEngine::ENGINE_SAMPLE_RATE) {
		return;
	}
	ClipRecorderState * st = static_cast<ClipRecorderState *>(user_data);
	if (st == nullptr || st->PausedAtomic.load(std::memory_order_acquire)) {
		return;
	}
	st->AudioRing.Push(interleaved, static_cast<std::size_t>(frame_count) * static_cast<std::size_t>(channels));
}

void Update_Pause_Locked(std::int64_t now_ns)
{
	bool const want_paused = !_Clip.BenchmarkHookAllowed && (!_Clip.Focused || _Clip.Minimized);
	if (_Clip.Mode == CaptureMode::Idle) {
		_Clip.PausedAtomic.store(false, std::memory_order_release);
		return;
	}
	if (want_paused && !_Clip.Pacer.Paused) {
		_Clip.Pacer.Pause(now_ns);
		_Clip.PausedAtomic.store(true, std::memory_order_release);
		Backend_Clip_Discard_In_Flight();
	} else if (!want_paused && _Clip.Pacer.Paused) {
		_Clip.Pacer.Resume(now_ns);
		_Clip.PausedAtomic.store(false, std::memory_order_release);
	}
}

void Clip_Worker_Main(void)
{
	PerfMon::Name_Current_Thread(L"OpenTS Clip");
	ClipEncoderConfig cfg;
	std::string short_name;
	int fps = 30;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		cfg.OutputPath = _Clip.OutputPath;
		cfg.ClipsDir = _Clip.ClipsDir;
		cfg.Width = _Clip.EncW;
		cfg.Height = _Clip.EncH;
		cfg.Fps = _Clip.EncFps;
		cfg.VideoBitrate = _Clip.EncVideoBitrate;
		cfg.IncludeAudio = _Clip.IncludeAudio;
		cfg.AudioSampleRate = static_cast<int>(AudioEngine::ENGINE_SAMPLE_RATE);
		cfg.AudioChannels = static_cast<int>(AudioEngine::ENGINE_CHANNELS);
		cfg.AudioBitrate = _Clip.EncAudioBitrate;
		cfg.PreferHardware = true;
		cfg.MinFreeDiskBytes = ClipPacing::MIN_FREE_DISK_BYTES;
		cfg.MaxDurationSec = ClipPacing::DEFAULT_MAX_DURATION_SEC;
		short_name = _Clip.ShortName;
		fps = _Clip.EncFps;
	}

	ClipEncoder encoder;
	std::string open_err;
	if (!encoder.Open(cfg, &open_err)) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		_Clip.Mode = CaptureMode::Idle;
		_Clip.StopRequested = true;
		_Clip.FrameQueue.clear();
		_Clip.Pacer.Reset();
		_Clip.PausedAtomic.store(false, std::memory_order_release);
		Queue_Message_Locked(encoder.Is_Low_Disk()
			? "Cannot start clip recording: not enough free disk space."
			: ("Clip recording unavailable: " + open_err));
		_Clip.DoneCv.notify_all();
		return;
	}

	DebugString("ClipCapture: recording started (%dx%d @ %d FPS, %s, audio=%s -> %s)\n",
		cfg.Width, cfg.Height, cfg.Fps,
		encoder.Get_Stats().UsedHardwareEncoder ? "hardware H.264" : "software H.264",
		cfg.IncludeAudio ? "on" : "off",
		short_name.c_str());

	std::vector<std::int16_t> audio_pcm(AUDIO_CHUNK_FRAMES * static_cast<std::size_t>(cfg.AudioChannels));
	std::vector<std::uint8_t> last_nv12;
	std::int64_t next_video_frame = 0;
	std::int64_t total_audio_frames = 0;
	bool write_failed = false;
	bool low_disk_stop = false;
	bool max_duration_stop = false;
	bool device_lost = false;

	auto drain_audio = [&](bool flush_tail) {
		if (!cfg.IncludeAudio || write_failed) {
			return;
		}
		std::size_t const channels = static_cast<std::size_t>(cfg.AudioChannels);
		std::size_t const min_samples = flush_tail ? channels : (AUDIO_CHUNK_FRAMES * channels);
		while (_Clip.AudioRing.Available_Read() >= min_samples) {
			std::size_t const got_samples = _Clip.AudioRing.Pop_S16(audio_pcm.data(), audio_pcm.size());
			std::size_t const got_frames = got_samples / channels;
			if (got_frames == 0) {
				break;
			}
			std::int64_t const apts = (total_audio_frames * ClipPacing::HNS_PER_SECOND) / cfg.AudioSampleRate;
			if (!encoder.Write_Audio_Pcm_S16(audio_pcm.data(), got_frames, apts)) {
				write_failed = true;
				low_disk_stop = encoder.Is_Low_Disk();
				break;
			}
			total_audio_frames += static_cast<std::int64_t>(got_frames);
		}
	};

	for (;;) {
		PendingVideoFrame frame;
		bool has_frame = false;
		bool stopping = false;
		bool paused = false;
		{
			std::unique_lock<std::mutex> lock(_Clip.Lock);
			_Clip.Cv.wait_for(lock, std::chrono::milliseconds(15), [] {
				return(!_Clip.FrameQueue.empty() || _Clip.StopRequested);
			});
			paused = _Clip.Pacer.Paused;
			if (!_Clip.FrameQueue.empty()) {
				frame = std::move(_Clip.FrameQueue.front());
				_Clip.FrameQueue.pop_front();
				has_frame = true;
			}
			stopping = _Clip.StopRequested;
			device_lost = _Clip.DeviceLostStop;
			if (!stopping && _Clip.Pacer.Max_Duration_Reached(Now_Steady_Ns())) {
				_Clip.StopRequested = true;
				_Clip.Mode = CaptureMode::Idle;
				stopping = true;
				max_duration_stop = true;
			}
		}

		if (paused) {
			_Clip.AudioRing.Discard_All();
		} else {
			drain_audio(false);
		}

		if (has_frame && !write_failed) {
			std::int64_t const target_idx = std::max<std::int64_t>(
				next_video_frame,
				(frame.PtsHns * static_cast<std::int64_t>(fps) + ClipPacing::HNS_PER_SECOND / 2) / ClipPacing::HNS_PER_SECOND);
			std::int64_t const gap = target_idx - next_video_frame;
			if (gap > 0 && !last_nv12.empty()) {
				std::int64_t const dup_count = std::min<std::int64_t>(gap, 3);
				for (std::int64_t d = 0; d < dup_count && !write_failed; ++d) {
					std::int64_t const pts = (next_video_frame * ClipPacing::HNS_PER_SECOND) / fps;
					std::int64_t const dur = ((next_video_frame + 1) * ClipPacing::HNS_PER_SECOND) / fps - pts;
					if (!encoder.Write_Video_Nv12(last_nv12.data(), last_nv12.size(), pts, dur)) {
						write_failed = true;
						low_disk_stop = encoder.Is_Low_Disk();
					} else {
						next_video_frame++;
					}
				}
			}
			if (!write_failed) {
				std::int64_t const pts = (next_video_frame * ClipPacing::HNS_PER_SECOND) / fps;
				std::int64_t const dur = ((next_video_frame + 1) * ClipPacing::HNS_PER_SECOND) / fps - pts;
				if (!encoder.Write_Video_Nv12(frame.Nv12.data(), frame.Nv12.size(), pts, dur)) {
					write_failed = true;
					low_disk_stop = encoder.Is_Low_Disk();
				} else {
					next_video_frame++;
					last_nv12 = std::move(frame.Nv12);
				}
			}
		}

		if (write_failed) {
			std::lock_guard<std::mutex> lock(_Clip.Lock);
			_Clip.Mode = CaptureMode::Idle;
			_Clip.StopRequested = true;
			break;
		}
		if (stopping && !has_frame) {
			drain_audio(true);
			break;
		}
	}

	std::string fin_err;
	bool const has_frames = (next_video_frame > 0);
	bool finalized = false;
	if (has_frames && (!write_failed || low_disk_stop)) {
		finalized = encoder.Finalize(&fin_err);
	} else {
		encoder.Abort();
	}

	ClipEncoderStats const stats = encoder.Get_Stats();
	DebugString("ClipCapture: finished (ok=%d, video_frames=%llu, audio_frames=%llu, hw=%d, err=%s)\n",
		finalized ? 1 : 0,
		static_cast<unsigned long long>(stats.VideoFramesWritten),
		static_cast<unsigned long long>(stats.AudioFramesWritten),
		stats.UsedHardwareEncoder ? 1 : 0,
		fin_err.empty() ? stats.FailureReason.c_str() : fin_err.c_str());

	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		_Clip.Mode = CaptureMode::Idle;
		_Clip.StopRequested = true;
		_Clip.FrameQueue.clear();
		_Clip.Pacer.Reset();
		_Clip.PausedAtomic.store(false, std::memory_order_release);
		if (finalized) {
			if (device_lost) {
				Queue_Message_Locked("Clip saved (graphics device reset): " + short_name);
			} else if (low_disk_stop) {
				Queue_Message_Locked("Clip saved (low disk space): " + short_name);
			} else if (max_duration_stop) {
				Queue_Message_Locked("Clip saved (5-minute limit reached): " + short_name);
			} else {
				Queue_Message_Locked("Clip saved: " + short_name);
			}
		} else if (low_disk_stop) {
			Queue_Message_Locked("Clip recording stopped: low disk space.");
		} else {
			Queue_Message_Locked("Clip recording failed.");
		}
		_Clip.DoneCv.notify_all();
	}
}

void Buffer_Worker_Main(void)
{
	PerfMon::Name_Current_Thread(L"OpenTS Clip");
	ClipRing::RingEncoderConfig cfg;
	int fps = 30;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		cfg.Width = _Clip.EncW;
		cfg.Height = _Clip.EncH;
		cfg.Fps = _Clip.EncFps;
		cfg.VideoBitrate = _Clip.EncVideoBitrate;
		cfg.IncludeAudio = _Clip.IncludeAudio;
		cfg.AudioSampleRate = static_cast<int>(AudioEngine::ENGINE_SAMPLE_RATE);
		cfg.AudioChannels = static_cast<int>(AudioEngine::ENGINE_CHANNELS);
		cfg.AudioBitrate = _Clip.EncAudioBitrate;
		cfg.PreferHardware = true;
		cfg.WindowSeconds = std::max(1, _Clip.BufferWindowSec);
		cfg.MaxRamBytes = ClipRing::MAX_RING_RAM_BYTES;
		fps = _Clip.EncFps;
	}

	ClipRing::LiveRingEncoder ring_enc;
	std::string open_err;
	if (!ring_enc.Open(cfg, &open_err)) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		_Clip.Mode = CaptureMode::Idle;
		_Clip.StopRequested = true;
		_Clip.BufferFailedPermanently = true;
		_Clip.FrameQueue.clear();
		_Clip.Pacer.Reset();
		_Clip.PausedAtomic.store(false, std::memory_order_release);
		Queue_Message_Locked("Instant replay buffer unavailable: " + open_err);
		_Clip.DoneCv.notify_all();
		return;
	}

	{
		std::lock_guard<std::mutex> rlock(_Clip.RingEncPtrLock);
		_Clip.ActiveRingEncoder = &ring_enc;
	}

	DebugString("ClipCapture: rolling buffer armed (%ds, %dx%d @ %d FPS, %s, audio=%s, max=%zuMB)\n",
		cfg.WindowSeconds, cfg.Width, cfg.Height, cfg.Fps,
		ring_enc.Used_Hardware_Encoder() ? "hardware H.264" : "software H.264",
		cfg.IncludeAudio ? "on" : "off",
		cfg.MaxRamBytes / (1024u * 1024u));

	std::vector<std::int16_t> audio_pcm(AUDIO_CHUNK_FRAMES * static_cast<std::size_t>(cfg.AudioChannels));
	std::vector<std::uint8_t> last_nv12;
	std::int64_t next_video_frame = 0;
	std::int64_t total_audio_frames = 0;
	bool enc_failed = false;

	auto drain_audio = [&]() {
		if (!cfg.IncludeAudio || enc_failed) {
			return;
		}
		std::size_t const channels = static_cast<std::size_t>(cfg.AudioChannels);
		std::size_t const min_samples = AUDIO_CHUNK_FRAMES * channels;
		while (_Clip.AudioRing.Available_Read() >= min_samples) {
			std::size_t const got_samples = _Clip.AudioRing.Pop_S16(audio_pcm.data(), audio_pcm.size());
			std::size_t const got_frames = got_samples / channels;
			if (got_frames == 0) {
				break;
			}
			std::int64_t const apts = (total_audio_frames * ClipPacing::HNS_PER_SECOND) / cfg.AudioSampleRate;
			ring_enc.Encode_Audio_Pcm_S16(audio_pcm.data(), got_frames, apts);
			total_audio_frames += static_cast<std::int64_t>(got_frames);
		}
	};

	for (;;) {
		PendingVideoFrame frame;
		bool has_frame = false;
		bool stopping = false;
		bool paused = false;
		{
			std::unique_lock<std::mutex> lock(_Clip.Lock);
			_Clip.Cv.wait_for(lock, std::chrono::milliseconds(15), [] {
				return(!_Clip.FrameQueue.empty() || _Clip.StopRequested);
			});
			paused = _Clip.Pacer.Paused;
			if (!_Clip.FrameQueue.empty()) {
				frame = std::move(_Clip.FrameQueue.front());
				_Clip.FrameQueue.pop_front();
				has_frame = true;
			}
			stopping = _Clip.StopRequested;
		}

		if (stopping) {
			break;
		}
		if (paused) {
			_Clip.AudioRing.Discard_All();
			continue;
		}
		drain_audio();

		if (has_frame) {
			std::int64_t const target_idx = std::max<std::int64_t>(
				next_video_frame,
				(frame.PtsHns * static_cast<std::int64_t>(fps) + ClipPacing::HNS_PER_SECOND / 2) / ClipPacing::HNS_PER_SECOND);
			std::int64_t const gap = target_idx - next_video_frame;
			if (gap > 0 && !last_nv12.empty()) {
				std::int64_t const dup_count = std::min<std::int64_t>(gap, 3);
				for (std::int64_t d = 0; d < dup_count && !enc_failed; ++d) {
					std::int64_t const pts = (next_video_frame * ClipPacing::HNS_PER_SECOND) / fps;
					std::int64_t const dur = ((next_video_frame + 1) * ClipPacing::HNS_PER_SECOND) / fps - pts;
					if (!ring_enc.Encode_Video_Nv12(last_nv12.data(), last_nv12.size(), pts, dur)) {
						enc_failed = true;
					} else {
						next_video_frame++;
					}
				}
			}
			if (!enc_failed) {
				std::int64_t const pts = (next_video_frame * ClipPacing::HNS_PER_SECOND) / fps;
				std::int64_t const dur = ((next_video_frame + 1) * ClipPacing::HNS_PER_SECOND) / fps - pts;
				if (!ring_enc.Encode_Video_Nv12(frame.Nv12.data(), frame.Nv12.size(), pts, dur)) {
					enc_failed = true;
				} else {
					next_video_frame++;
					last_nv12 = std::move(frame.Nv12);
				}
			}
		}

		if (enc_failed) {
			break;
		}
	}

	std::size_t const final_bytes = ring_enc.Ring_Memory_Bytes();
	std::size_t const final_pkts = ring_enc.Ring_Video_Count();
	{
		std::lock_guard<std::mutex> rlock(_Clip.RingEncPtrLock);
		_Clip.ActiveRingEncoder = nullptr;
	}
	ring_enc.Close();

	DebugString("ClipCapture: rolling buffer stopped (packets=%zu, ram=%zuKB, failed=%d)\n",
		final_pkts, final_bytes / 1024u, enc_failed ? 1 : 0);

	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		_Clip.Mode = CaptureMode::Idle;
		_Clip.StopRequested = true;
		_Clip.FrameQueue.clear();
		_Clip.Pacer.Reset();
		_Clip.PausedAtomic.store(false, std::memory_order_release);
		if (enc_failed) {
			_Clip.BufferFailedPermanently = true;
			Queue_Message_Locked("Instant replay buffer stopped: encoder error.");
		}
		_Clip.DoneCv.notify_all();
	}
}

void Stop_Capture_Internal(bool device_lost, int join_timeout_ms)
{
	Backend_Set_Clip_Capture(false, 0, 0, 30);
	Backend_Set_Clip_Rec_Badge(false, false, 0);

	bool had_tap = false;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		had_tap = _Clip.AudioTapActive;
		_Clip.AudioTapActive = false;
		if (!_Clip.WorkerRunning && _Clip.Mode == CaptureMode::Idle) {
			return;
		}
		_Clip.Mode = CaptureMode::Idle;
		_Clip.StopRequested = true;
		if (device_lost) {
			_Clip.DeviceLostStop = true;
		}
		_Clip.PausedAtomic.store(false, std::memory_order_release);
	}
	if (had_tap) {
		AudioEngine::Set_Audio_Tap(nullptr, nullptr);
	}
	_Clip.Cv.notify_all();

	std::thread worker_to_join;
	{
		std::unique_lock<std::mutex> lock(_Clip.Lock);
		if (join_timeout_ms > 0) {
			_Clip.DoneCv.wait_for(lock, std::chrono::milliseconds(join_timeout_ms), [] {
				return(_Clip.Mode == CaptureMode::Idle && _Clip.FrameQueue.empty());
			});
		}
		if (_Clip.Worker.joinable()) {
			worker_to_join = std::move(_Clip.Worker);
		}
		_Clip.WorkerRunning = false;
	}
	if (worker_to_join.joinable()) {
		worker_to_join.join();
	}
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		_Clip.AudioRing.Release();
		_Clip.DeviceLostStop = false;
	}
}

void Join_Save_Worker(void)
{
	std::thread save_to_join;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		if (_Clip.SaveWorker.joinable()) {
			save_to_join = std::move(_Clip.SaveWorker);
		}
		_Clip.SaveJoinPending = false;
	}
	if (save_to_join.joinable()) {
		save_to_join.join();
	}
}

bool Start_Rolling_Buffer_Internal(void)
{
	int const window_sec = ClipRing::Sanitize_Buffer_Seconds(CaptureOptions.ReplayBufferSeconds);
	if (window_sec <= 0) {
		return(false);
	}
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		if (!Clip_Recording_Allowed_Locked() || _Clip.Mode != CaptureMode::Idle || _Clip.WorkerRunning || _Clip.BufferFailedPermanently) {
			return(false);
		}
	}
	if (!GpuPost_Get_Clip_Nv12_Program(nullptr)) {
		return(false);
	}

	int const quality = Resolve_Clip_Quality();
	ClipPacing::QualitySpec const spec = ClipPacing::Get_Quality_Spec(quality);
	bool const live_audio = CaptureOptions.IncludeGameAudio && AudioEngine::Is_Available();

	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		if (_Clip.Mode != CaptureMode::Idle || _Clip.WorkerRunning) {
			return(false);
		}
		_Clip.EncQuality = quality;
		_Clip.EncW = spec.Width;
		_Clip.EncH = spec.Height;
		_Clip.EncFps = spec.Fps;
		_Clip.EncVideoBitrate = spec.VideoBitrate;
		_Clip.EncAudioBitrate = spec.AudioBitrate;
		_Clip.IncludeAudio = live_audio;
		_Clip.BufferWindowSec = window_sec;
		_Clip.OutputPath.clear();
		_Clip.ShortName.clear();
		_Clip.ClipsDir.clear();
		_Clip.FrameQueue.clear();
		_Clip.Overload.Reset();
		_Clip.Pacer.Begin(Now_Steady_Ns(), spec.Fps, ROLLING_UNBOUNDED_DURATION_SEC);
		_Clip.StopRequested = false;
		_Clip.DeviceLostStop = false;
		_Clip.Mode = CaptureMode::RollingBuffer;
		_Clip.PausedAtomic.store(false, std::memory_order_release);
		if (live_audio) {
			_Clip.AudioRing.Allocate(1u << 18);
			_Clip.AudioTapActive = true;
		} else {
			_Clip.AudioRing.Release();
			_Clip.AudioTapActive = false;
		}
		Update_Pause_Locked(Now_Steady_Ns());
		_Clip.WorkerRunning = true;
		_Clip.Worker = std::thread(Buffer_Worker_Main);
	}

	if (live_audio) {
		AudioEngine::Set_Audio_Tap(Clip_Audio_Tap_Callback, &_Clip);
	}
	Backend_Set_Clip_Capture(true, spec.Width, spec.Height, spec.Fps);
	Backend_Set_Clip_Rec_Badge(false, false, 0);
	return(true);
}

}	// namespace


std::string ClipCapture_Folder_Path(void)
{
	std::string const raw = User_File_Write_Name("Clips");
	std::error_code ec;
	std::filesystem::path const abs = std::filesystem::absolute(std::filesystem::path(raw), ec);
	return(ec ? raw : abs.string());
}


bool ClipCapture_Open_Folder(void)
{
	if (!ScreenCapLogic::Folder_Open_Allowed(
		Spawner_Background(),
		Spawner_Benchmark_Frames() > 0,
		Spawner_Frame_Checksum(),
		Shot_Harness_Active())) {
		return(false);
	}
	std::string const folder = ClipCapture_Folder_Path();
	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::path(folder), ec);
	if (ec || !std::filesystem::is_directory(std::filesystem::path(folder), ec)) {
		return(false);
	}
	std::string const args = "\"" + folder + "\"";
	return(reinterpret_cast<INT_PTR>(ShellExecuteA(nullptr, "open", "explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL)) > 32);
}


void ClipCapture_On_Startup(void)
{
	std::string const clips_dir = ClipCapture_Folder_Path();
	int const removed = ClipEncoder_Cleanup_Orphaned_Parts(clips_dir.c_str());
	if (removed > 0) {
		DebugString("ClipCapture: cleaned up %d leftover .mp4.part file(s) in %s\n", removed, clips_dir.c_str());
	}
}


void ClipCapture_Shutdown(int timeout_ms)
{
	Stop_Capture_Internal(false, timeout_ms);
	Join_Save_Worker();
}


void ClipCapture_Toggle_Record(void)
{
	CaptureMode mode = CaptureMode::Idle;
	bool running = false;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		mode = _Clip.Mode;
		running = _Clip.WorkerRunning;
	}
	if (mode == CaptureMode::LiveRecord) {
		Stop_Capture_Internal(false, 5000);
		ClipCapture_Service();
		return;
	}
	if (mode == CaptureMode::RollingBuffer || running) {
		Stop_Capture_Internal(false, 3000);
	}

	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		if (!Clip_Recording_Allowed_Locked()) {
			return;
		}
	}

	if (!GpuPost_Get_Clip_Nv12_Program(nullptr)) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		Queue_Message_Locked("Clip recording unavailable: graphics capture shader not ready.");
		return;
	}

	std::string clips_dir;
	std::string full_path;
	std::string short_name;
	std::string path_err;
	if (!Pick_Output_Clip_Path(clips_dir, full_path, short_name, path_err)) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		Queue_Message_Locked("Cannot start clip recording: " + path_err);
		return;
	}

	int const quality = Resolve_Clip_Quality();
	ClipPacing::QualitySpec const spec = ClipPacing::Get_Quality_Spec(quality);
	bool const live_audio = CaptureOptions.IncludeGameAudio && AudioEngine::Is_Available();

	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		_Clip.EncQuality = quality;
		_Clip.EncW = spec.Width;
		_Clip.EncH = spec.Height;
		_Clip.EncFps = spec.Fps;
		_Clip.EncVideoBitrate = spec.VideoBitrate;
		_Clip.EncAudioBitrate = spec.AudioBitrate;
		_Clip.IncludeAudio = live_audio;
		_Clip.OutputPath = full_path;
		_Clip.ShortName = short_name;
		_Clip.ClipsDir = clips_dir;
		_Clip.FrameQueue.clear();
		_Clip.Overload.Reset();
		_Clip.Pacer.Begin(Now_Steady_Ns(), spec.Fps, ClipPacing::DEFAULT_MAX_DURATION_SEC);
		_Clip.StopRequested = false;
		_Clip.DeviceLostStop = false;
		_Clip.Mode = CaptureMode::LiveRecord;
		_Clip.PausedAtomic.store(false, std::memory_order_release);
		if (live_audio) {
			_Clip.AudioRing.Allocate(1u << 18);
			_Clip.AudioTapActive = true;
		} else {
			_Clip.AudioRing.Release();
			_Clip.AudioTapActive = false;
		}
		Update_Pause_Locked(Now_Steady_Ns());
		_Clip.WorkerRunning = true;
		_Clip.Worker = std::thread(Clip_Worker_Main);
	}

	if (live_audio) {
		AudioEngine::Set_Audio_Tap(Clip_Audio_Tap_Callback, &_Clip);
	}
	Backend_Set_Clip_Capture(true, spec.Width, spec.Height, spec.Fps);
	Backend_Set_Clip_Rec_Badge(true, false, 0);
}


void ClipCapture_Save_Buffer(void)
{
	int const window_sec = ClipRing::Sanitize_Buffer_Seconds(CaptureOptions.ReplayBufferSeconds);
	CaptureMode mode = CaptureMode::Idle;
	bool save_busy = false;
	bool need_reap_save = false;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		if (!Clip_Recording_Allowed_Locked()) {
			return;
		}
		mode = _Clip.Mode;
		save_busy = _Clip.SaveInFlight;
		need_reap_save = _Clip.SaveJoinPending && !_Clip.SaveInFlight;
	}

	if (need_reap_save) {
		Join_Save_Worker();
	}

	if (mode == CaptureMode::LiveRecord) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		Queue_Message_Locked("Stop live recording before saving the instant replay buffer.");
		return;
	}
	if (window_sec <= 0) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		Queue_Message_Locked("Instant replay buffer is off - enable it in Options -> Controls.");
		return;
	}
	if (mode != CaptureMode::RollingBuffer) {
		Start_Rolling_Buffer_Internal();
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		Queue_Message_Locked("No instant replay footage buffered yet.");
		return;
	}
	if (save_busy) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		Queue_Message_Locked("Already saving an instant replay clip...");
		return;
	}

	ClipRing::RingSnapshot snapshot;
	bool snap_ok = false;
	{
		std::lock_guard<std::mutex> rlock(_Clip.RingEncPtrLock);
		if (_Clip.ActiveRingEncoder != nullptr) {
			snap_ok = _Clip.ActiveRingEncoder->Snapshot(window_sec, snapshot);
		}
	}
	if (!snap_ok) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		Queue_Message_Locked("No instant replay footage buffered yet.");
		return;
	}

	std::string clips_dir;
	std::string full_path;
	std::string short_name;
	std::string path_err;
	if (!Pick_Output_Clip_Path(clips_dir, full_path, short_name, path_err)) {
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		Queue_Message_Locked("Cannot save instant replay: " + path_err);
		return;
	}

	ClipRing::RingRemuxConfig remux_cfg;
	remux_cfg.OutputPath = full_path;
	remux_cfg.ClipsDir = clips_dir;
	remux_cfg.MinFreeDiskBytes = ClipPacing::MIN_FREE_DISK_BYTES;

	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		if (_Clip.SaveWorker.joinable()) {
			// Should already be reaped; guard defensively.
			Queue_Message_Locked("Already saving an instant replay clip...");
			return;
		}
		_Clip.SaveInFlight = true;
		_Clip.SaveJoinPending = false;
		_Clip.SaveWorker = std::thread([snap = std::move(snapshot), remux_cfg, short_name]() mutable {
			std::string err;
			bool low_disk = false;
			bool const ok = ClipRing::Remux_Snapshot_To_Mp4(snap, remux_cfg, &err, &low_disk);
			DebugString("ClipCapture: instant replay remux finished (ok=%d, video_pkts=%zu, audio_pkts=%zu, file=%s, err=%s)\n",
				ok ? 1 : 0,
				snap.Video.size(),
				snap.Audio.size(),
				short_name.c_str(),
				err.c_str());
			std::lock_guard<std::mutex> lock(_Clip.Lock);
			if (ok) {
				Queue_Message_Locked("Instant replay saved: " + short_name);
			} else if (low_disk) {
				Queue_Message_Locked("Cannot save instant replay: not enough free disk space.");
			} else {
				Queue_Message_Locked("Instant replay save failed.");
			}
			_Clip.SaveInFlight = false;
			_Clip.SaveJoinPending = true;
			_Clip.SaveDoneCv.notify_all();
		});
	}
}


void ClipCapture_Apply_Options(void)
{
	int const want_sec = ClipRing::Sanitize_Buffer_Seconds(CaptureOptions.ReplayBufferSeconds);
	int const want_quality = Resolve_Clip_Quality();
	bool const want_audio = CaptureOptions.IncludeGameAudio && AudioEngine::Is_Available();

	bool need_stop = false;
	bool need_start = false;
	bool update_window_only = false;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		_Clip.BufferFailedPermanently = false;
		if (_Clip.Mode == CaptureMode::LiveRecord) {
			return;
		}
		if (want_sec <= 0) {
			need_stop = (_Clip.Mode == CaptureMode::RollingBuffer || _Clip.WorkerRunning);
		} else if (_Clip.Mode == CaptureMode::RollingBuffer) {
			if (_Clip.EncQuality == want_quality && _Clip.IncludeAudio == want_audio) {
				_Clip.BufferWindowSec = want_sec;
				update_window_only = true;
			} else {
				need_stop = true;
				need_start = true;
			}
		} else {
			need_stop = _Clip.WorkerRunning;
			need_start = true;
		}
	}

	if (update_window_only) {
		std::lock_guard<std::mutex> rlock(_Clip.RingEncPtrLock);
		if (_Clip.ActiveRingEncoder != nullptr) {
			_Clip.ActiveRingEncoder->Set_Window_Seconds(want_sec);
		}
		return;
	}
	if (need_stop) {
		Stop_Capture_Internal(false, 3000);
	}
	if (need_start) {
		Start_Rolling_Buffer_Internal();
	}
}


bool ClipCapture_Is_Recording(void)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	return(_Clip.Mode == CaptureMode::LiveRecord);
}


bool ClipCapture_Is_Buffer_Active(void)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	return(_Clip.Mode == CaptureMode::RollingBuffer);
}


bool ClipCapture_Is_Paused(void)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	return(_Clip.Mode != CaptureMode::Idle && _Clip.Pacer.Paused);
}


bool ClipCapture_Is_Capture_Active(void)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	return(_Clip.Mode != CaptureMode::Idle);
}


bool ClipCapture_Poll_Frame_Due(std::int64_t & out_pts_hns)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	if (_Clip.Mode == CaptureMode::Idle) {
		out_pts_hns = 0;
		return(false);
	}
	std::int64_t const now_ns = Now_Steady_Ns();
	Update_Pause_Locked(now_ns);
	return(_Clip.Pacer.Poll_Capture_Due(now_ns, out_pts_hns));
}


void ClipCapture_Submit_Video_Frame(std::uint8_t const * nv12_data, std::size_t nv12_bytes, std::int64_t pts_hns)
{
	if (nv12_data == nullptr || nv12_bytes == 0) {
		return;
	}
	bool notify = false;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		if (_Clip.Mode == CaptureMode::Idle || _Clip.Pacer.Paused) {
			return;
		}
		std::int64_t const now_ns = Now_Steady_Ns();
		if (_Clip.FrameQueue.size() >= ClipPacing::MAX_CPU_FRAME_QUEUE) {
			if (_Clip.Overload.Record_Frame(now_ns, true)) {
				Queue_Message_Locked("Video encoder overloaded - lower clip quality in Options.");
			}
			return;
		}
		_Clip.Overload.Record_Frame(now_ns, false);
		PendingVideoFrame frame;
		frame.Nv12.assign(nv12_data, nv12_data + nv12_bytes);
		frame.PtsHns = pts_hns;
		_Clip.FrameQueue.push_back(std::move(frame));
		notify = true;
	}
	if (notify) {
		_Clip.Cv.notify_one();
	}
}


void ClipCapture_Note_Gpu_Slot_Dropped(void)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	if (_Clip.Mode == CaptureMode::Idle || _Clip.Pacer.Paused) {
		return;
	}
	if (_Clip.Overload.Record_Frame(Now_Steady_Ns(), true)) {
		Queue_Message_Locked("Video encoder overloaded - lower clip quality in Options.");
	}
}


void ClipCapture_On_Device_Lost(void)
{
	CaptureMode mode = CaptureMode::Idle;
	bool running = false;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		mode = _Clip.Mode;
		running = _Clip.WorkerRunning;
	}
	if (mode == CaptureMode::LiveRecord) {
		Stop_Capture_Internal(true, 3000);
	} else if (mode == CaptureMode::RollingBuffer || running) {
		Stop_Capture_Internal(false, 2000);
	}
}


void ClipCapture_On_Focus_Change(bool focused)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	_Clip.Focused = focused;
	Update_Pause_Locked(Now_Steady_Ns());
}


void ClipCapture_On_Minimized(bool minimized)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	_Clip.Minimized = minimized;
	Update_Pause_Locked(Now_Steady_Ns());
}


void ClipCapture_Service(void)
{
	bool need_reap = false;
	bool need_reap_save = false;
	bool want_arm_buffer = false;
	bool rec_active = false;
	bool rec_paused = false;
	int elapsed_ms = 0;
	std::deque<std::string> messages;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		if (_Clip.WorkerRunning && _Clip.Mode == CaptureMode::Idle && _Clip.StopRequested) {
			need_reap = true;
		}
		if (_Clip.SaveJoinPending && !_Clip.SaveInFlight) {
			need_reap_save = true;
		}
		if (_Clip.Mode == CaptureMode::LiveRecord) {
			std::int64_t const now_ns = Now_Steady_Ns();
			Update_Pause_Locked(now_ns);
			rec_active = true;
			rec_paused = _Clip.Pacer.Paused;
			elapsed_ms = static_cast<int>(_Clip.Pacer.Elapsed_Ns(now_ns) / 1000000ll);
		} else if (_Clip.Mode == CaptureMode::RollingBuffer) {
			Update_Pause_Locked(Now_Steady_Ns());
		} else if (!_Clip.WorkerRunning && !_Clip.BufferFailedPermanently
			&& ClipRing::Sanitize_Buffer_Seconds(CaptureOptions.ReplayBufferSeconds) > 0
			&& Clip_Recording_Allowed_Locked()) {
			want_arm_buffer = true;
		}
		messages.swap(_Clip.PendingMessages);
	}

	if (need_reap) {
		Stop_Capture_Internal(false, 2000);
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		while (!_Clip.PendingMessages.empty()) {
			messages.push_back(std::move(_Clip.PendingMessages.front()));
			_Clip.PendingMessages.pop_front();
		}
	}
	if (need_reap_save) {
		Join_Save_Worker();
	}
	if (want_arm_buffer && !need_reap) {
		Start_Rolling_Buffer_Internal();
	}

	Backend_Set_Clip_Rec_Badge(rec_active, rec_paused, elapsed_ms);
	for (std::string const & msg : messages) {
		Show_Clip_Message(msg);
	}
}


void ClipCapture_Set_Benchmark_Hook_Allowed(bool allowed)
{
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	_Clip.BenchmarkHookAllowed = allowed;
}


bool ClipCapture_Wait_Idle(int timeout_ms)
{
	std::unique_lock<std::mutex> lock(_Clip.Lock);
	return(_Clip.DoneCv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [] {
		return(_Clip.Mode == CaptureMode::Idle && !_Clip.WorkerRunning);
	}));
}


bool ClipCapture_Wait_Save_Idle(int timeout_ms)
{
	{
		std::unique_lock<std::mutex> lock(_Clip.Lock);
		bool const ok = _Clip.SaveDoneCv.wait_for(lock, std::chrono::milliseconds(timeout_ms), [] {
			return(!_Clip.SaveInFlight);
		});
		if (!ok) {
			return(false);
		}
	}
	Join_Save_Worker();
	return(true);
}


void ClipCapture_Note_Bench_Frame(int, bool recording)
{
	std::int64_t const now_ns = Now_Steady_Ns();
	std::lock_guard<std::mutex> lock(_Clip.Lock);
	if (_Clip.BenchLastNs > 0 && now_ns > _Clip.BenchLastNs) {
		double const ms = static_cast<double>(now_ns - _Clip.BenchLastNs) / 1000000.0;
		if (ms > 0.0 && ms < 2000.0) {
			if (recording) {
				_Clip.BenchRecMs.push_back(ms);
			} else {
				_Clip.BenchIdleMs.push_back(ms);
			}
		}
	}
	_Clip.BenchLastNs = now_ns;
}


void ClipCapture_Log_Bench_Frame_Times(void)
{
	std::vector<double> idle;
	std::vector<double> rec;
	{
		std::lock_guard<std::mutex> lock(_Clip.Lock);
		idle.swap(_Clip.BenchIdleMs);
		rec.swap(_Clip.BenchRecMs);
		_Clip.BenchLastNs = 0;
	}
	auto summarize = [](std::vector<double> & v, double & median_ms, double & mean_ms) {
		if (v.empty()) { median_ms = 0.0; mean_ms = 0.0; return; }
		std::sort(v.begin(), v.end());
		median_ms = v[v.size() / 2];
		double sum = 0.0;
		for (double x : v) sum += x;
		mean_ms = sum / static_cast<double>(v.size());
	};
	double idle_med = 0.0, idle_mean = 0.0, rec_med = 0.0, rec_mean = 0.0;
	summarize(idle, idle_med, idle_mean);
	summarize(rec, rec_med, rec_mean);
	DebugString("[CLIPBENCH] frame_times idle(n=%zu median=%.2fms mean=%.2fms) recording(n=%zu median=%.2fms mean=%.2fms)\n",
		idle.size(), idle_med, idle_mean, rec.size(), rec_med, rec_mean);
}
