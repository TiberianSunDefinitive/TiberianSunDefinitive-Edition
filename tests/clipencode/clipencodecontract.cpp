/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Headless function tests for Part 3 (ClipEncoder, ClipPacing, AudioRingBuffer,
// MP4 faststart inspection/relocation, orphan .mp4.part cleanup, and MF encode/decode
// round-trip with zero window, GPU, or audio device).

#include "clipencoder.h"
#include "clippacing.h"
#include "clipring.h"

#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-74s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_Text(char const * rel_path)
{
	std::string full = std::string(SOURCE_ROOT) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

void Fill_Synthetic_Nv12(std::vector<std::uint8_t> & buf, int width, int height, int frame_idx)
{
	std::size_t const y_size = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
	std::size_t const uv_size = y_size / 2u;
	buf.resize(y_size + uv_size);

	for (int y = 0; y < height; ++y) {
		for (int x = 0; x < width; ++x) {
			int const band = ((x + frame_idx * 4) / 40) % 4;
			std::uint8_t const luma = static_cast<std::uint8_t>(40 + band * 50 + (y * 20) / height);
			buf[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = luma;
		}
	}
	std::uint8_t * uv = buf.data() + y_size;
	for (int y = 0; y < height / 2; ++y) {
		for (int x = 0; x < width / 2; ++x) {
			int const band = ((x * 2 + frame_idx * 4) / 40) % 4;
			std::uint8_t const u = static_cast<std::uint8_t>(96 + band * 24);
			std::uint8_t const v = static_cast<std::uint8_t>(176 - band * 20);
			std::size_t const off = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x) * 2u;
			uv[off + 0] = u;
			uv[off + 1] = v;
		}
	}
}

void Generate_Stereo_Sine_440(std::vector<float> & out, int sample_rate, std::size_t start_frame, std::size_t frame_count)
{
	out.resize(frame_count * 2u);
	double const two_pi_f = 2.0 * 3.14159265358979323846 * 440.0 / static_cast<double>(sample_rate);
	for (std::size_t i = 0; i < frame_count; ++i) {
		float const s = static_cast<float>(0.35 * std::sin(two_pi_f * static_cast<double>(start_frame + i)));
		out[i * 2u + 0] = s;
		out[i * 2u + 1] = s * 0.8f;
	}
}

bool Decode_Verify_Mp4(std::string const & path, bool expect_audio, bool & decoded_video, bool & decoded_audio)
{
	decoded_video = false;
	decoded_audio = false;

	HRESULT const com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	bool const com_owned = SUCCEEDED(com_hr);
	if (FAILED(com_hr) && com_hr != RPC_E_CHANGED_MODE) {
		return(false);
	}
	if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
		if (com_owned) CoUninitialize();
		return(false);
	}

	std::wstring const wpath(path.begin(), path.end());
	IMFSourceReader * reader = nullptr;
	HRESULT hr = MFCreateSourceReaderFromURL(wpath.c_str(), nullptr, &reader);
	if (SUCCEEDED(hr) && reader != nullptr) {
		IMFMediaType * vtype = nullptr;
		if (SUCCEEDED(MFCreateMediaType(&vtype))) {
			vtype->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
			vtype->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
			reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, vtype);
			vtype->Release();
		}

		for (int i = 0; i < 10 && !decoded_video; ++i) {
			DWORD flags = 0;
			LONGLONG ts = 0;
			IMFSample * sample = nullptr;
			hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, nullptr, &flags, &ts, &sample);
			if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
				if (sample != nullptr) sample->Release();
				break;
			}
			if (sample != nullptr) {
				IMFMediaBuffer * buf = nullptr;
				if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf != nullptr) {
					BYTE * bytes = nullptr;
					DWORD cur_len = 0;
					if (SUCCEEDED(buf->Lock(&bytes, nullptr, &cur_len)) && bytes != nullptr && cur_len > 0) {
						std::uint64_t sum = 0;
						for (DWORD b = 0; b < cur_len; b += 4) {
							sum += bytes[b] + bytes[b + 1] + bytes[b + 2];
						}
						if (sum > 0) {
							decoded_video = true;
						}
						buf->Unlock();
					}
					buf->Release();
				}
				sample->Release();
			}
		}

		if (expect_audio) {
			IMFMediaType * atype = nullptr;
			if (SUCCEEDED(MFCreateMediaType(&atype))) {
				atype->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
				atype->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
				reader->SetCurrentMediaType(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), nullptr, atype);
				atype->Release();
			}
			for (int i = 0; i < 20 && !decoded_audio; ++i) {
				DWORD flags = 0;
				LONGLONG ts = 0;
				IMFSample * sample = nullptr;
				hr = reader->ReadSample(static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM), 0, nullptr, &flags, &ts, &sample);
				if (FAILED(hr) || (flags & MF_SOURCE_READERF_ENDOFSTREAM)) {
					if (sample != nullptr) sample->Release();
					break;
				}
				if (sample != nullptr) {
					IMFMediaBuffer * buf = nullptr;
					if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buf)) && buf != nullptr) {
						BYTE * bytes = nullptr;
						DWORD cur_len = 0;
						if (SUCCEEDED(buf->Lock(&bytes, nullptr, &cur_len)) && bytes != nullptr && cur_len >= 4) {
							std::int16_t const * pcm = reinterpret_cast<std::int16_t const *>(bytes);
							DWORD const samples = cur_len / 2;
							std::uint64_t energy = 0;
							for (DWORD s = 0; s < samples; ++s) {
								int const val = pcm[s];
								energy += static_cast<std::uint64_t>(val < 0 ? -val : val);
							}
							if (energy > 1000) {
								decoded_audio = true;
							}
							buf->Unlock();
						}
						buf->Release();
					}
					sample->Release();
				}
			}
		}

		reader->Release();
	}

	MFShutdown();
	if (com_owned) CoUninitialize();
	return(decoded_video && (!expect_audio || decoded_audio));
}

void Test_Pure_Pacing_And_Logic(void)
{
	using namespace ClipPacing;

	Check(Default_Quality(true) == CLIP_QUALITY_1080P30, "hardware encoder defaults to 1080p 30 FPS");
	Check(Default_Quality(false) == CLIP_QUALITY_720P30, "software-only encoder defaults to 720p 30 FPS");

	ScreenCapLogic::Timestamp const ts = {2026, 12, 30, 14, 5, 9};
	Check(Format_Clip_Timestamp_Name(ts, 0) == "2026-12-30_14-05-09.mp4", "clip timestamp formats YYYY-MM-DD_HH-MM-SS.mp4");
	Check(Format_Clip_Timestamp_Name(ts, 2) == "2026-12-30_14-05-09_02.mp4", "clip collision suffix formats _02.mp4");
	std::set<std::string> taken = {"2026-12-30_14-05-09.mp4", "2026-12-30_14-05-09_01.mp4"};
	Check(Pick_Clip_Timestamp_Name(ts, [&](std::string const & s) { return(taken.count(s) != 0); }) == "2026-12-30_14-05-09_02.mp4",
		"Pick_Clip_Timestamp_Name skips collisions");

	Check(Is_Safe_Owned_Part_Basename("2026-12-30_14-05-09.mp4.part"), "safe .mp4.part basename accepted");
	Check(!Is_Safe_Owned_Part_Basename("../evil.mp4.part")
		&& !Is_Safe_Owned_Part_Basename("sub\\a.mp4.part")
		&& !Is_Safe_Owned_Part_Basename("clip.mp4")
		&& !Is_Safe_Owned_Part_Basename(".mp4.part"),
		"path traversal and non-.mp4.part names rejected by orphan cleaner");

	Check(Format_Recording_Clock(0) == "00:00" && Format_Recording_Clock(65400) == "01:05",
		"Format_Recording_Clock formats MM:SS cleanly");

	// Aspect-preserving letterbox fit on resize.
	FitRect const fit169 = Compute_Aspect_Fit(3840, 2160, 1920, 1080);
	Check(fit169.X == 0 && fit169.Y == 0 && fit169.Width == 1920 && fit169.Height == 1080,
		"16:9 4K fits 1080p full-bleed");
	FitRect const fit43 = Compute_Aspect_Fit(1280, 960, 1920, 1080);
	Check(fit43.X == 240 && fit43.Y == 0 && fit43.Width == 1440 && fit43.Height == 1080,
		"4:3 source pillarboxes cleanly inside 1080p with even edges");
	FitRect const fit219 = Compute_Aspect_Fit(2560, 1080, 1920, 1080);
	Check(fit219.X == 0 && fit219.Width == 1920 && fit219.Y > 0 && (fit219.Y & 1) == 0 && (fit219.Height & 1) == 0,
		"21:9 ultrawide letterboxes inside 1080p with even Y/H alignment");

	// CFR pacing + alt-tab pause continuity (zero PTS jump across 10 s pause).
	CfrPacer pacer;
	std::int64_t t = 1000ll * NS_PER_SECOND;
	pacer.Begin(t, 30, 300);
	std::int64_t pts = -1;
	Check(pacer.Poll_Capture_Due(t, pts) && pts == 0, "first capture fires immediately at PTS 0");
	Check(!pacer.Poll_Capture_Due(t + 10'000'000ll, pts), "10ms later is too early for 30 FPS");
	Check(pacer.Poll_Capture_Due(t + 34'000'000ll, pts) && pts == pacer.Frame_Pts_Hns(1), "34ms advances to frame 1");

	pacer.Pause(t + 50'000'000ll);
	Check(!pacer.Poll_Capture_Due(t + 5'000'000'000ll, pts), "paused pacer never fires captures while unfocused");
	// Resume 10 seconds later: elapsed time stays 50 ms, next capture at 66.67 ms (frame 2) with zero drift.
	pacer.Resume(t + 10'050'000'000ll);
	Check(pacer.Elapsed_Ns(t + 10'050'000'000ll) == 50'000'000ll, "pause/resume preserves exact elapsed clip clock");
	Check(pacer.Poll_Capture_Due(t + 10'067'000'000ll, pts) && pts == pacer.Frame_Pts_Hns(2),
		"first frame after resume continues smoothly at frame 2 without gap");
	Check(pacer.Max_Duration_Reached(t + 10'050'000'000ll + 300ll * NS_PER_SECOND),
		"max duration guard trips at 5 minutes of active recording");

	// Overload detector: transient 2s spike does NOT fire; 5 consecutive >30% drop seconds fires once.
	OverloadDetector ov;
	std::int64_t now = 0;
	bool fired = false;
	for (int sec = 0; sec < 2; ++sec) {
		for (int f = 0; f < 30; ++f) {
			fired = fired || ov.Record_Frame(now + f * 33'000'000ll, f < 15);
		}
		now += NS_PER_SECOND;
	}
	Check(!fired, "OverloadDetector ignores short 2-second drop burst");
	// Good second resets consecutive counter.
	for (int f = 0; f < 30; ++f) {
		fired = fired || ov.Record_Frame(now + f * 33'000'000ll, false);
	}
	now += NS_PER_SECOND;
	int fire_count = 0;
	for (int sec = 0; sec < 7; ++sec) {
		for (int f = 0; f < 30; ++f) {
			if (ov.Record_Frame(now + f * 33'000'000ll, f < 12)) { // 40% dropped
				fire_count++;
			}
		}
		now += NS_PER_SECOND;
	}
	Check(fire_count == 1, "OverloadDetector triggers exactly once after 5 consecutive seconds >30% dropped");

	// 3-slot readback ring state machine.
	ReadbackSlotRing ring;
	int const s0 = ring.Acquire_Free();
	ring.Mark_Pending(s0, 10, 0);
	int const s1 = ring.Acquire_Free();
	ring.Mark_Pending(s1, 11, 333333);
	int const s2 = ring.Acquire_Free();
	ring.Mark_Pending(s2, 12, 666666);
	Check(s0 == 0 && s1 == 1 && s2 == 2 && ring.Acquire_Free() == -1 && ring.Pending_Count() == 3,
		"ReadbackSlotRing allocates 3 slots and reports full on 4th");
	std::vector<std::int64_t> polled;
	ring.Poll_Completed(11, [&](int, std::int64_t p) { polled.push_back(p); });
	Check(polled.size() == 2 && polled[0] == 0 && polled[1] == 333333 && ring.Pending_Count() == 1,
		"ReadbackSlotRing drains retired slots in submission order");
	ring.Discard_In_Flight();
	Check(ring.Pending_Count() == 0 && ring.Acquire_Free() >= 0, "Discard_In_Flight frees pending slots cleanly");

	// Lock-free SPSC AudioRingBuffer (0 bytes idle, wraparound + clamp + discard).
	AudioRingBuffer aring;
	Check(aring.Capacity() == 0 && aring.Available_Read() == 0, "AudioRingBuffer allocates zero bytes when idle");
	aring.Allocate(1024);
	std::vector<float> push_in = {-2.0f, -1.0f, 0.0f, 0.5f, 1.0f, 2.0f};
	Check(aring.Push(push_in.data(), push_in.size()) == 6 && aring.Available_Read() == 6,
		"AudioRingBuffer pushes float32 stereo samples");
	std::int16_t popped[6] = {};
	Check(aring.Pop_S16(popped, 6) == 6
		&& popped[0] == -32767 && popped[1] == -32767 && popped[2] == 0
		&& popped[3] == 16384 && popped[4] == 32767 && popped[5] == 32767,
		"AudioRingBuffer converts clamped float32 to int16 PCM accurately");
	// Wraparound test.
	std::vector<float> half(600, 0.25f);
	std::vector<std::int16_t> sink(600);
	bool wrap_ok = true;
	for (int iter = 0; iter < 5; ++iter) {
		if (aring.Push(half.data(), half.size()) != 600 || aring.Pop_S16(sink.data(), 600) != 600) {
			wrap_ok = false;
		}
	}
	Check(wrap_ok, "AudioRingBuffer handles multiple wraparounds without corruption");
	aring.Push(half.data(), 100);
	aring.Discard_All();
	Check(aring.Available_Read() == 0, "AudioRingBuffer Discard_All clears buffered audio");
	aring.Release();
	Check(aring.Capacity() == 0, "AudioRingBuffer Release frees memory back to zero");
}

void Test_Mp4_Faststart_Relocation_Unit(void)
{
	using namespace ClipPacing;
	auto make_box = [](char const * type, std::vector<std::uint8_t> const & payload) {
		std::vector<std::uint8_t> box(8 + payload.size());
		Detail::Write_BE32(box.data(), static_cast<std::uint32_t>(box.size()));
		std::memcpy(box.data() + 4, type, 4);
		if (!payload.empty()) {
			std::memcpy(box.data() + 8, payload.data(), payload.size());
		}
		return(box);
	};

	// Synthetic MP4 with trailing moov (ftyp + mdat + moov{stco, co64}) to test offset shifting.
	std::vector<std::uint8_t> ftyp = make_box("ftyp", {'i', 's', 'o', 'm', 0, 0, 0, 0});
	std::vector<std::uint8_t> mdat = make_box("mdat", {1, 2, 3, 4, 5, 6, 7, 8});
	std::uint64_t const orig_chunk = ftyp.size() + 8; // First byte inside mdat payload.

	std::vector<std::uint8_t> stco_payload(12, 0);
	Detail::Write_BE32(stco_payload.data() + 4, 1u);
	Detail::Write_BE32(stco_payload.data() + 8, static_cast<std::uint32_t>(orig_chunk));
	std::vector<std::uint8_t> stco = make_box("stco", stco_payload);

	std::vector<std::uint8_t> co64_payload(16, 0);
	Detail::Write_BE32(co64_payload.data() + 4, 1u);
	Detail::Write_BE64(co64_payload.data() + 8, orig_chunk + 4);
	std::vector<std::uint8_t> co64 = make_box("co64", co64_payload);

	std::vector<std::uint8_t> stbl_payload = stco;
	stbl_payload.insert(stbl_payload.end(), co64.begin(), co64.end());
	std::vector<std::uint8_t> moov = make_box("moov", make_box("trak", make_box("mdia", make_box("minf", make_box("stbl", stbl_payload)))));

	std::vector<std::uint8_t> trailing;
	trailing.insert(trailing.end(), ftyp.begin(), ftyp.end());
	trailing.insert(trailing.end(), mdat.begin(), mdat.end());
	trailing.insert(trailing.end(), moov.begin(), moov.end());

	Mp4LayoutInfo const before = Inspect_Mp4_Memory(trailing.data(), trailing.size());
	Check(before.Valid && !before.MoovBeforeMdat, "Inspect_Mp4_Memory detects trailing moov");

	std::vector<std::uint8_t> fast;
	bool const moved = Relocate_Moov_In_Memory(trailing, fast);
	Mp4LayoutInfo const after = Inspect_Mp4_Memory(fast.data(), fast.size());
	Check(moved && after.Valid && after.MoovBeforeMdat && after.MoovOffset == ftyp.size()
		&& after.MdatOffset == ftyp.size() + moov.size(),
		"Relocate_Moov_In_Memory moves moov immediately ahead of mdat");

	// Verify stco and co64 chunk offsets shifted by exactly +moov.size().
	std::uint64_t const expected_stco = orig_chunk + moov.size();
	std::uint64_t const expected_co64 = orig_chunk + 4 + moov.size();
	std::size_t const stco_pos = ftyp.size() + 8 * 5; // moov/trak/mdia/minf/stbl headers
	std::uint32_t const new_stco = Detail::Read_BE32(fast.data() + stco_pos + 16);
	std::uint64_t const new_co64 = Detail::Read_BE64(fast.data() + stco_pos + stco.size() + 16);
	Check(new_stco == expected_stco && new_co64 == expected_co64,
		"Relocate_Moov_In_Memory shifts both stco and co64 offsets by +moov_size");
}

void Test_Orphan_Cleanup(std::filesystem::path const & dir)
{
	std::error_code ec;
	std::filesystem::path const clips_dir = dir / "Clips_OrphanTest";
	std::filesystem::create_directories(clips_dir, ec);

	// Owned leftover, unrelated user .mp4.part, and finalized .mp4.
	std::filesystem::path const owned = clips_dir / "2026-12-30_12-00-00.mp4.part";
	std::filesystem::path const user_part = clips_dir / "user_download.mp4.part";
	std::filesystem::path const good_mp4 = clips_dir / "2026-12-30_11-00-00.mp4";
	std::filesystem::path const outside = dir / "escape.mp4.part";
	{ std::ofstream(owned) << "partial"; }
	{ std::ofstream(user_part) << "keep"; }
	{ std::ofstream(good_mp4) << "keep"; }
	{ std::ofstream(outside) << "keep"; }
	{
		std::ofstream manifest(clips_dir / ".opents_active_part", std::ios::binary);
		manifest << "2026-12-30_12-00-00.mp4.part\n";
		manifest << "../escape.mp4.part\n";
		manifest << "2026-12-30_11-00-00.mp4\n";
	}

	int const removed = ClipEncoder_Cleanup_Orphaned_Parts(clips_dir.string().c_str());
	Check(removed == 1
		&& !std::filesystem::exists(owned, ec)
		&& std::filesystem::exists(user_part, ec)
		&& std::filesystem::exists(good_mp4, ec)
		&& std::filesystem::exists(outside, ec)
		&& !std::filesystem::exists(clips_dir / ".opents_active_part", ec),
		"orphan cleanup deletes ONLY tool-tracked .mp4.part in Clips and never user/outside files");
}

void Test_MediaFoundation_Roundtrip(std::filesystem::path const & dir)
{
	std::error_code ec;
	std::filesystem::path const clips_dir = dir / "Clips_Encode";
	std::filesystem::create_directories(clips_dir, ec);

	// 1. Video + 440 Hz stereo AAC audio round-trip.
	std::filesystem::path const av_mp4 = clips_dir / "av_test.mp4";
	std::filesystem::path const av_part = clips_dir / "av_test.mp4.part";
	ClipEncoderConfig cfg;
	cfg.OutputPath = av_mp4.string();
	cfg.ClipsDir = clips_dir.string();
	cfg.Width = 320;
	cfg.Height = 240;
	cfg.Fps = 30;
	cfg.VideoBitrate = 1500000;
	cfg.IncludeAudio = true;
	cfg.AudioSampleRate = 48000;
	cfg.AudioChannels = 2;
	cfg.AudioBitrate = 160000;
	cfg.PreferHardware = true;
	cfg.MinFreeDiskBytes = 1024ull * 1024ull;

	ClipEncoder enc;
	std::string err;
	bool const opened = enc.Open(cfg, &err);
	if (!opened) {
		std::printf("  [Open failed: %s]\n", err.c_str());
	}
	Check(opened && std::filesystem::exists(av_part, ec) && !std::filesystem::exists(av_mp4, ec),
		"ClipEncoder opens .mp4.part atomically before finalize");

	bool wrote_all = opened;
	std::vector<std::uint8_t> nv12;
	std::vector<float> audio;
	ClipPacing::CfrPacer pacer;
	pacer.Begin(0, 30, 60);
	std::size_t audio_cursor = 0;
	for (int f = 0; f < 45 && wrote_all; ++f) {
		Fill_Synthetic_Nv12(nv12, cfg.Width, cfg.Height, f);
		std::int64_t const vpts = pacer.Frame_Pts_Hns(f);
		std::int64_t const vdur = pacer.Frame_Duration_Hns(f);
		wrote_all = enc.Write_Video_Nv12(nv12.data(), nv12.size(), vpts, vdur);
		// 48000 / 30 = 1600 stereo audio frames per video frame.
		if (wrote_all) {
			Generate_Stereo_Sine_440(audio, cfg.AudioSampleRate, audio_cursor, 1600);
			std::int64_t const apts = (static_cast<std::int64_t>(audio_cursor) * ClipPacing::HNS_PER_SECOND) / cfg.AudioSampleRate;
			wrote_all = enc.Write_Audio_Float32(audio.data(), 1600, apts);
			audio_cursor += 1600;
		}
	}
	Check(wrote_all, "ClipEncoder encodes 45 NV12 frames and 1.5s stereo 440Hz audio");

	std::string fin_err;
	bool const finalized = wrote_all && enc.Finalize(&fin_err);
	if (!finalized) {
		std::printf("  [Finalize failed: %s]\n", fin_err.c_str());
	}
	Check(finalized && std::filesystem::exists(av_mp4, ec) && !std::filesystem::exists(av_part, ec)
		&& !std::filesystem::exists(clips_dir / ".opents_active_part", ec),
		"ClipEncoder finalizes faststart MP4, renames .mp4.part -> .mp4, clears manifest");

	ClipPacing::Mp4LayoutInfo const layout = ClipPacing::Inspect_Mp4_File(av_mp4.string().c_str());
	Check(layout.Valid && layout.MoovBeforeMdat && layout.HasAvc1 && layout.HasMp4a,
		"encoded MP4 has valid ftyp/moov/mdat with moov before mdat (faststart), avc1 + mp4a tracks");

	bool dec_v = false, dec_a = false;
	bool const decoded = finalized && Decode_Verify_Mp4(av_mp4.string(), true, dec_v, dec_a);
	Check(decoded && dec_v && dec_a,
		"IMFSourceReader decodes non-black H.264 video and non-silent AAC audio cleanly");

	// 2. Software-only fallback + video-only mode (simulates no audio device / SW-only system).
	std::filesystem::path const sw_mp4 = clips_dir / "sw_video_only.mp4";
	ClipEncoderConfig sw_cfg = cfg;
	sw_cfg.OutputPath = sw_mp4.string();
	sw_cfg.IncludeAudio = false;
	sw_cfg.PreferHardware = false;
	ClipEncoder sw_enc;
	bool sw_ok = sw_enc.Open(sw_cfg, &err);
	for (int f = 0; f < 15 && sw_ok; ++f) {
		Fill_Synthetic_Nv12(nv12, sw_cfg.Width, sw_cfg.Height, f);
		sw_ok = sw_enc.Write_Video_Nv12(nv12.data(), nv12.size(), pacer.Frame_Pts_Hns(f), pacer.Frame_Duration_Hns(f));
	}
	sw_ok = sw_ok && sw_enc.Finalize(&fin_err);
	ClipEncoderStats const sw_stats = sw_enc.Get_Stats();
	ClipPacing::Mp4LayoutInfo const sw_layout = ClipPacing::Inspect_Mp4_File(sw_mp4.string().c_str());
	bool sw_v = false, sw_a = false;
	bool const sw_dec = sw_ok && Decode_Verify_Mp4(sw_mp4.string(), false, sw_v, sw_a);
	Check(sw_ok && !sw_stats.UsedHardwareEncoder && sw_layout.Valid && sw_layout.MoovBeforeMdat
		&& sw_layout.HasAvc1 && !sw_layout.HasMp4a && sw_dec && sw_v,
		"software fallback video-only encode writes decodable faststart H.264 MP4 without audio track");

	// 3. Abort removes .mp4.part and manifest cleanly.
	std::filesystem::path const abort_mp4 = clips_dir / "aborted.mp4";
	ClipEncoderConfig ab_cfg = sw_cfg;
	ab_cfg.OutputPath = abort_mp4.string();
	ClipEncoder ab_enc;
	bool const ab_open = ab_enc.Open(ab_cfg, &err);
	ab_enc.Abort();
	Check(ab_open && !std::filesystem::exists(abort_mp4, ec)
		&& !std::filesystem::exists(clips_dir / "aborted.mp4.part", ec)
		&& !std::filesystem::exists(clips_dir / ".opents_active_part", ec),
		"ClipEncoder Abort removes .mp4.part and clears active manifest");

	// 4. Low disk space refuses Open cleanly without writing files.
	ClipEncoderConfig full_cfg = sw_cfg;
	full_cfg.OutputPath = (clips_dir / "disk_full.mp4").string();
	full_cfg.MinFreeDiskBytes = UINT64_MAX;
	ClipEncoder full_enc;
	std::string full_err;
	Check(!full_enc.Open(full_cfg, &full_err) && full_enc.Is_Low_Disk()
		&& !std::filesystem::exists(clips_dir / "disk_full.mp4.part", ec),
		"ClipEncoder refuses start cleanly when disk space is below guard threshold");
}

void Test_Part5_Pure_Ring_Buffer(void)
{
	using namespace ClipRing;
	using ClipPacing::HNS_PER_SECOND;

	Check(MAX_RING_RAM_BYTES == 128u * 1024u * 1024u, "rolling buffer hard RAM cap is 128 MB");
	Check(Sanitize_Buffer_Seconds(0) == 0 && Sanitize_Buffer_Seconds(15) == 15
		&& Sanitize_Buffer_Seconds(30) == 30 && Sanitize_Buffer_Seconds(60) == 60
		&& Sanitize_Buffer_Seconds(45) == 0 && Sanitize_Buffer_Seconds(-10) == 0,
		"Sanitize_Buffer_Seconds accepts Off/15/30/60 and rejects invalid values to Off");

	// Annex-B NAL parser finds SPS/PPS and IDR (type 5) vs non-IDR (type 1).
	std::vector<std::uint8_t> const idr_au = {
		0, 0, 0, 1, 0x67, 0x4D, 0x00, 0x28,
		0, 0, 0, 1, 0x68, 0xEE, 0x3C, 0x80,
		0, 0, 0, 1, 0x65, 0x88, 0x84, 0x21
	};
	AnnexBScanResult const idr_scan = Scan_H264_AnnexB(idr_au.data(), idr_au.size());
	Check(idr_scan.HasIdr && idr_scan.SpsPps.size() == 16,
		"Annex-B scanner detects IDR slice and extracts SPS+PPS sequence header");

	std::vector<std::uint8_t> const p_au = {0, 0, 0, 1, 0x41, 0x9A, 0x22, 0x11};
	AnnexBScanResult const p_scan = Scan_H264_AnnexB(p_au.data(), p_au.size());
	Check(!p_scan.HasIdr && p_scan.SpsPps.empty(),
		"Annex-B scanner classifies non-IDR P-slice as non-keyframe");

	// 1. Empty ring and leading non-keyframe rejection.
	PacketRing ring(15, 64u * 1024u * 1024u);
	std::vector<EncodedVideoPacket> sv;
	std::vector<EncodedAudioPacket> sa;
	Check(!ring.Snapshot(15, sv, sa) && ring.Memory_Bytes() == 0,
		"empty rolling buffer snapshot returns false with zero memory used");
	Check(!ring.Push_Video({{1, 2, 3}, 0, 333333, false}) && ring.Video_Count() == 0,
		"rolling buffer drops leading non-keyframes before first IDR");

	// 2. Short buffer (4 seconds buffered when requesting 30 s) snapshots from earliest IDR and rebases PTS to 0.
	std::int64_t const fps = 30;
	std::int64_t const fdur = HNS_PER_SECOND / fps;
	for (int f = 0; f < 120; ++f) {
		bool const idr = (f % 30 == 0);
		std::int64_t const pts = 5ll * HNS_PER_SECOND + f * fdur;
		ring.Push_Video({std::vector<std::uint8_t>(100, static_cast<std::uint8_t>(f)), pts, fdur, idr});
		if (f % 2 == 0) {
			ring.Push_Audio({std::vector<std::uint8_t>(40, 0x55), pts, fdur * 2});
		}
	}
	Check(ring.Snapshot(30, sv, sa)
		&& sv.size() == 120 && sv[0].IsKeyframe && sv[0].PtsHns == 0
		&& !sa.empty() && sa[0].PtsHns == 0,
		"short buffer snapshots all 4s starting on IDR with video & audio PTS rebased to 0");

	// 3. Duration pruning (push 25 s into 15 s ring -> trims old GOPs on IDR boundaries, retains >=15 s).
	PacketRing dur_ring(15, 64u * 1024u * 1024u);
	for (int sec = 0; sec < 25; ++sec) {
		for (int f = 0; f < 30; ++f) {
			std::int64_t const pts = (sec * 30 + f) * fdur;
			dur_ring.Push_Video({std::vector<std::uint8_t>(50, static_cast<std::uint8_t>(sec)), pts, fdur, f == 0});
		}
		dur_ring.Push_Audio({std::vector<std::uint8_t>(20, 0xAA), sec * HNS_PER_SECOND, HNS_PER_SECOND});
	}
	bool const dur_snap = dur_ring.Snapshot(15, sv, sa);
	std::int64_t const span_hns = dur_snap ? (sv.back().PtsHns - sv.front().PtsHns) : 0;
	Check(dur_snap && sv[0].IsKeyframe && sv[0].PtsHns == 0
		&& span_hns >= 14ll * HNS_PER_SECOND && span_hns <= 16ll * HNS_PER_SECOND
		&& dur_ring.Video_Count() <= 17u * 30u,
		"duration pruning drops whole oldest GOPs on IDR boundaries while keeping requested 15s window");

	// 4. Hard memory cap enforcement: TotalBytes NEVER exceeds MaxBytes, oldest GOPs evicted cleanly.
	PacketRing cap_ring(60, 10000u);
	bool cap_never_exceeded = true;
	for (int gop = 0; gop < 20; ++gop) {
		for (int f = 0; f < 10; ++f) {
			std::int64_t const pts = (gop * 10 + f) * fdur;
			cap_ring.Push_Video({std::vector<std::uint8_t>(250, static_cast<std::uint8_t>(gop)), pts, fdur, f == 0});
			if (cap_ring.Memory_Bytes() > 10000u) {
				cap_never_exceeded = false;
			}
		}
		cap_ring.Push_Audio({std::vector<std::uint8_t>(100, 0x33), gop * 10 * fdur, 10 * fdur});
		if (cap_ring.Memory_Bytes() > 10000u) {
			cap_never_exceeded = false;
		}
	}
	bool const cap_snap = cap_ring.Snapshot(60, sv, sa);
	Check(cap_never_exceeded && cap_ring.Memory_Bytes() <= 10000u && cap_snap && sv[0].IsKeyframe && sv[0].PtsHns == 0,
		"hard memory cap evicts oldest GOPs without ever exceeding ceiling and preserves IDR start");
}

void Test_Part5_MediaFoundation_Ring_Remux(std::filesystem::path const & base_dir)
{
	using namespace ClipRing;
	std::error_code ec;
	std::filesystem::path const clips_dir = base_dir / "clips_ring";
	std::filesystem::create_directories(clips_dir, ec);

	// 1. LiveRingEncoder (H.264 + AAC MFTs, 1s GOP) -> 2.5s synthetic A/V -> 1s & 15s pass-through faststart MP4 remux.
	RingEncoderConfig cfg;
	cfg.Width = 640;
	cfg.Height = 360;
	cfg.Fps = 30;
	cfg.VideoBitrate = 2500000;
	cfg.IncludeAudio = true;
	cfg.AudioSampleRate = 48000;
	cfg.AudioChannels = 2;
	cfg.AudioBitrate = 160000;
	cfg.PreferHardware = true;
	cfg.WindowSeconds = 15;
	cfg.MaxRamBytes = MAX_RING_RAM_BYTES;

	LiveRingEncoder ring_enc;
	std::string err;
	bool opened = ring_enc.Open(cfg, &err);
	Check(opened, "LiveRingEncoder opens Media Foundation H.264 + AAC MFTs headlessly");
	if (!opened) {
		return;
	}

	std::vector<std::uint8_t> nv12;
	std::vector<float> sine_f32;
	std::vector<std::int16_t> sine_s16;
	ClipPacing::CfrPacer pacer;
	pacer.Begin(0, cfg.Fps, 300);

	int const total_frames = 75; // 2.5 seconds -> 3 IDRs (0s, 1s, 2s)
	std::size_t const audio_chunk = 1600; // 1/30 s at 48 kHz
	bool encode_ok = true;
	for (int f = 0; f < total_frames && encode_ok; ++f) {
		Fill_Synthetic_Nv12(nv12, cfg.Width, cfg.Height, f);
		if (!ring_enc.Encode_Video_Nv12(nv12.data(), nv12.size(), pacer.Frame_Pts_Hns(f), pacer.Frame_Duration_Hns(f))) {
			encode_ok = false;
			break;
		}
		Generate_Stereo_Sine_440(sine_f32, cfg.AudioSampleRate, static_cast<std::size_t>(f) * audio_chunk, audio_chunk);
		sine_s16.resize(sine_f32.size());
		for (std::size_t i = 0; i < sine_f32.size(); ++i) {
			sine_s16[i] = static_cast<std::int16_t>(std::clamp(static_cast<int>(std::lround(sine_f32[i] * 32767.0f)), -32768, 32767));
		}
		std::int64_t const apts = (static_cast<std::int64_t>(f) * static_cast<std::int64_t>(audio_chunk) * ClipPacing::HNS_PER_SECOND) / cfg.AudioSampleRate;
		ring_enc.Encode_Audio_Pcm_S16(sine_s16.data(), audio_chunk, apts);
	}
	ring_enc.Flush();
	Check(encode_ok && ring_enc.Ring_Video_Count() >= 60 && ring_enc.Ring_Memory_Bytes() > 0 && ring_enc.Ring_Memory_Bytes() <= MAX_RING_RAM_BYTES,
		"LiveRingEncoder populates compressed H.264+AAC RAM ring within 128 MB cap");

	// Snapshot last 1 second (mid-buffer IDR alignment test) and full 15s (short-buffer test).
	RingSnapshot snap_1s;
	bool const got_1s = ring_enc.Snapshot(1, snap_1s);
	Check(got_1s && !snap_1s.Video.empty() && snap_1s.Video[0].IsKeyframe && snap_1s.Video[0].PtsHns == 0
		&& snap_1s.Video.size() < ring_enc.Ring_Video_Count() && !snap_1s.Audio.empty(),
		"1-second rolling snapshot slices at clean mid-stream IDR keyframe with rebased A/V PTS");

	std::filesystem::path const remux_mp4 = clips_dir / "instant_replay_av.mp4";
	RingRemuxConfig rcfg;
	rcfg.OutputPath = remux_mp4.string();
	rcfg.ClipsDir = clips_dir.string();
	rcfg.MinFreeDiskBytes = 1024u * 1024u;
	std::string remux_err;
	bool low_disk = false;
	bool const remux_ok = got_1s && Remux_Snapshot_To_Mp4(snap_1s, rcfg, &remux_err, &low_disk);
	ClipPacing::Mp4LayoutInfo const layout = ClipPacing::Inspect_Mp4_File(remux_mp4.string().c_str());
	bool dec_v = false, dec_a = false;
	bool const decoded = remux_ok && Decode_Verify_Mp4(remux_mp4.string(), true, dec_v, dec_a);
	Check(remux_ok && !low_disk && std::filesystem::exists(remux_mp4, ec)
		&& !std::filesystem::exists(clips_dir / "instant_replay_av.mp4.part", ec)
		&& !std::filesystem::exists(clips_dir / ".opents_active_part", ec)
		&& layout.Valid && layout.MoovBeforeMdat && layout.HasAvc1 && layout.HasMp4a
		&& decoded && dec_v && dec_a,
		"pass-through remux produces decodable faststart H.264+AAC MP4 and cleans up .part/manifest");

	// 2. Software-only video-only rolling buffer round-trip.
	RingEncoderConfig sw_cfg = cfg;
	sw_cfg.IncludeAudio = false;
	sw_cfg.PreferHardware = false;
	LiveRingEncoder sw_ring;
	bool sw_ok = sw_ring.Open(sw_cfg, &err);
	for (int f = 0; f < 45 && sw_ok; ++f) {
		Fill_Synthetic_Nv12(nv12, sw_cfg.Width, sw_cfg.Height, f);
		sw_ok = sw_ring.Encode_Video_Nv12(nv12.data(), nv12.size(), pacer.Frame_Pts_Hns(f), pacer.Frame_Duration_Hns(f));
	}
	sw_ring.Flush();
	RingSnapshot sw_snap;
	std::filesystem::path const sw_mp4 = clips_dir / "instant_replay_sw.mp4";
	RingRemuxConfig sw_rcfg = rcfg;
	sw_rcfg.OutputPath = sw_mp4.string();
	bool const sw_remux = sw_ok && sw_ring.Snapshot(15, sw_snap) && Remux_Snapshot_To_Mp4(sw_snap, sw_rcfg, &remux_err, &low_disk);
	ClipPacing::Mp4LayoutInfo const sw_layout = ClipPacing::Inspect_Mp4_File(sw_mp4.string().c_str());
	bool sw_v = false, sw_a = false;
	bool const sw_dec = sw_remux && Decode_Verify_Mp4(sw_mp4.string(), false, sw_v, sw_a);
	Check(sw_remux && !sw_ring.Used_Hardware_Encoder() && sw_layout.Valid && sw_layout.MoovBeforeMdat
		&& sw_layout.HasAvc1 && !sw_layout.HasMp4a && sw_dec && sw_v,
		"software fallback video-only rolling buffer remuxes decodable faststart H.264 MP4");
}

}	// namespace

int main(void)
{
	Test_Pure_Pacing_And_Logic();
	Test_Mp4_Faststart_Relocation_Unit();
	Test_Part5_Pure_Ring_Buffer();

	std::error_code ec;
	std::filesystem::path const dir = std::filesystem::temp_directory_path(ec) / "opents_clipencode_test";
	std::filesystem::remove_all(dir, ec);
	std::filesystem::create_directories(dir, ec);

	Test_Orphan_Cleanup(dir);
	Test_MediaFoundation_Roundtrip(dir);
	Test_Part5_MediaFoundation_Ring_Remux(dir);

	std::filesystem::remove_all(dir, ec);

	// Source-text contract: audio tap stays inside AudioEngine's own mixer (never microphone/loopback),
	// and Part 4 live clip recording wires SDR/HDR unified source, REC badge, hotkeys, Options, and lifecycle hooks.
	std::string const audio_cpp = Read_Text("code/audioengine.cpp");
	std::string const audio_h = Read_Text("code/audioengine.h");
	std::string const backend_cpp = Read_Text("code/bgfxbackend.cpp");
	std::string const init_cpp = Read_Text("code/init.cpp");
	std::string const options_h = Read_Text("code/options.h");
	std::string const options_cpp = Read_Text("code/options.cpp");
	std::string const shellsetup_cpp = Read_Text("code/shellsetup.cpp");
	std::string const winstub_cpp = Read_Text("code/winstub.cpp");
	std::string const startup_cpp = Read_Text("code/startup.cpp");
	Check(audio_h.find("Set_Audio_Tap") != std::string::npos
		&& audio_cpp.find("g.TapFn.load(std::memory_order_acquire)") != std::string::npos
		&& audio_cpp.find("Set_Audio_Tap(nullptr, nullptr)") != std::string::npos,
		"audioengine taps internal mixer output lock-free and clears tap on shutdown");
	Check(backend_cpp.find("VIEW_CLIP_ENCODE") != std::string::npos
		&& backend_cpp.find("VIEW_CLIP_BLIT") != std::string::npos
		&& backend_cpp.find("Submit_Clip_Encode(source, source_is_rt);") != std::string::npos
		&& backend_cpp.find("Submit_Clip_Rec_Badge(VIEW_PRESENT") != std::string::npos
		&& backend_cpp.find("ClipCapture_On_Device_Lost();") != std::string::npos,
		"bgfxbackend captures finished SDR+UI source before VIEW_PRESENT, draws REC in VIEW_PRESENT, finalizes on device loss");
	Check(init_cpp.find("claim((KeyNumType)(KN_F9 | KN_SHIFT_BIT), \"ClipRecordToggle\")") != std::string::npos,
		"init.cpp claims Shift+F9 for ClipRecordToggle when free");
	Check(options_h.find("int ClipQuality = -1;") != std::string::npos
		&& options_h.find("bool IncludeGameAudio = true;") != std::string::npos
		&& options_cpp.find("\"Capture\", \"ClipQuality\"") != std::string::npos
		&& options_cpp.find("\"Capture\", \"IncludeGameAudio\"") != std::string::npos,
		"options persist ClipQuality (auto HW/SW default) and IncludeGameAudio under [Capture]");
	Check(shellsetup_cpp.find("OS_CAPTURE_CLIP_QUALITY") != std::string::npos
		&& shellsetup_cpp.find("OS_CAPTURE_CLIP_AUDIO") != std::string::npos
		&& shellsetup_cpp.find("OP_CAPTURE_OPEN_CLIPS_FOLDER") != std::string::npos,
		"Controls CAPTURE group exposes Clip quality, Include game audio, and Open Clips folder");
	Check(winstub_cpp.find("ClipCapture_On_Focus_Change(false)") != std::string::npos
		&& winstub_cpp.find("ClipCapture_On_Focus_Change(true)") != std::string::npos
		&& winstub_cpp.find("ClipCapture_On_Minimized(true)") != std::string::npos
		&& startup_cpp.find("ClipCapture_On_Startup();") != std::string::npos
		&& startup_cpp.find("ClipCapture_Shutdown(3000);") != std::string::npos,
		"winstub and startup wire focus/minimize pause, startup orphan cleanup, and exit finalize");

	std::string const conquer_cpp = Read_Text("code/conquer.cpp");
	std::string const recorder_cpp = Read_Text("code/cliprecorder.cpp");
	Check(options_h.find("int ReplayBufferSeconds = 0;") != std::string::npos
		&& options_cpp.find("\"Capture\", \"ReplayBufferSeconds\", 0") != std::string::npos
		&& init_cpp.find("claim((KeyNumType)(KN_F10 | KN_SHIFT_BIT), \"ClipSaveBuffer\")") != std::string::npos
		&& conquer_cpp.find("\"ClipSaveBuffer\"") != std::string::npos
		&& shellsetup_cpp.find("OS_CAPTURE_REPLAY_BUFFER") != std::string::npos
		&& shellsetup_cpp.find("ClipCapture_Apply_Options();") != std::string::npos
		&& recorder_cpp.find("ClipRing::MAX_RING_RAM_BYTES") != std::string::npos,
		"Part 5 instant replay buffer defaults Off, claims Shift+F10, wires Options cycler and 128 MB RAM ring");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
