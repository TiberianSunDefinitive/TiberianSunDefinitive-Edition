/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "clipencoder.h"

#include <windows.h>
#include <codecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <vector>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "mf.lib")
#pragma comment(lib, "ole32.lib")

namespace {

constexpr char const ORPHAN_MANIFEST_NAME[] = ".opents_active_part";

template <typename T>
class ComPtr
{
	public:
		ComPtr(void) : Ptr(nullptr) {}
		~ComPtr(void) { Reset(); }
		ComPtr(ComPtr const &) = delete;
		ComPtr & operator=(ComPtr const &) = delete;
		void Reset(void) { if (Ptr != nullptr) { Ptr->Release(); Ptr = nullptr; } }
		T ** operator&(void) { Reset(); return(&Ptr); }
		T * operator->(void) const { return(Ptr); }
		T * Get(void) const { return(Ptr); }
		explicit operator bool(void) const { return(Ptr != nullptr); }

	private:
		T * Ptr;
};

std::wstring To_Wide_Path(std::string const & text)
{
	if (text.empty()) {
		return(std::wstring());
	}
	int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
	UINT cp = CP_UTF8;
	if (len <= 1) {
		cp = CP_ACP;
		len = MultiByteToWideChar(cp, 0, text.c_str(), -1, nullptr, 0);
	}
	if (len <= 1) {
		return(std::wstring());
	}
	std::wstring wide(static_cast<std::size_t>(len), L'\0');
	MultiByteToWideChar(cp, 0, text.c_str(), -1, &wide[0], len);
	wide.resize(static_cast<std::size_t>(len - 1));
	return(wide);
}

std::mutex & Manifest_Lock(void)
{
	static std::mutex lock;
	return(lock);
}

void Update_Active_Part_Manifest(std::string const & clips_dir, std::string const & part_basename, bool add)
{
	if (clips_dir.empty() || !ClipPacing::Is_Safe_Owned_Part_Basename(part_basename)) {
		return;
	}
	std::lock_guard<std::mutex> guard(Manifest_Lock());
	std::error_code ec;
	std::filesystem::path const dir_path(clips_dir);
	std::filesystem::path const manifest = dir_path / ORPHAN_MANIFEST_NAME;

	std::set<std::string> entries;
	{
		std::ifstream in(manifest, std::ios::binary);
		std::string line;
		while (std::getline(in, line)) {
			while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
				line.pop_back();
			}
			if (ClipPacing::Is_Safe_Owned_Part_Basename(line)) {
				entries.insert(line);
			}
		}
	}

	if (add) {
		entries.insert(part_basename);
	} else {
		entries.erase(part_basename);
	}

	if (entries.empty()) {
		std::filesystem::remove(manifest, ec);
		return;
	}
	std::ofstream out(manifest, std::ios::binary | std::ios::trunc);
	if (out) {
		for (std::string const & item : entries) {
			out << item << "\n";
		}
		out.flush();
	}
}

std::string Format_Hresult_Error(char const * stage, HRESULT hr)
{
	char buf[192];
	std::snprintf(buf, sizeof(buf), "%s (0x%08X)", stage != nullptr ? stage : "Media Foundation error", static_cast<unsigned>(hr));
	return(std::string(buf));
}

bool Stream_Copy_Bytes(std::ifstream & src, std::ofstream & dst, std::uint64_t offset, std::uint64_t count)
{
	src.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
	if (!src) {
		return(false);
	}
	std::vector<char> chunk(1024u * 1024u);
	std::uint64_t left = count;
	while (left > 0) {
		std::size_t const step = static_cast<std::size_t>(std::min<std::uint64_t>(left, chunk.size()));
		if (!src.read(chunk.data(), static_cast<std::streamsize>(step))) {
			return(false);
		}
		if (!dst.write(chunk.data(), static_cast<std::streamsize>(step))) {
			return(false);
		}
		left -= step;
	}
	return(true);
}

bool Configure_Video_Streams(
	IMFSinkWriter * writer,
	ClipEncoderConfig const & cfg,
	DWORD & out_video_index,
	std::string & err)
{
	ComPtr<IMFMediaType> out_type;
	HRESULT hr = MFCreateMediaType(&out_type);
	if (FAILED(hr)) { err = Format_Hresult_Error("MFCreateMediaType(video out)", hr); return(false); }

	hr = out_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
	if (SUCCEEDED(hr)) hr = out_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_AVG_BITRATE, static_cast<UINT32>(cfg.VideoBitrate));
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
	if (SUCCEEDED(hr)) hr = MFSetAttributeSize(out_type.Get(), MF_MT_FRAME_SIZE, static_cast<UINT32>(cfg.Width), static_cast<UINT32>(cfg.Height));
	if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(out_type.Get(), MF_MT_FRAME_RATE, static_cast<UINT32>(cfg.Fps), 1u);
	if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(out_type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1u, 1u);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
	if (FAILED(hr)) { err = Format_Hresult_Error("Configure H.264 output type", hr); return(false); }

	hr = writer->AddStream(out_type.Get(), &out_video_index);
	if (FAILED(hr)) { err = Format_Hresult_Error("IMFSinkWriter::AddStream(H.264)", hr); return(false); }

	ComPtr<IMFMediaType> in_type;
	hr = MFCreateMediaType(&in_type);
	if (FAILED(hr)) { err = Format_Hresult_Error("MFCreateMediaType(video in)", hr); return(false); }

	hr = in_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
	if (SUCCEEDED(hr)) hr = in_type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
	if (SUCCEEDED(hr)) hr = MFSetAttributeSize(in_type.Get(), MF_MT_FRAME_SIZE, static_cast<UINT32>(cfg.Width), static_cast<UINT32>(cfg.Height));
	if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(in_type.Get(), MF_MT_FRAME_RATE, static_cast<UINT32>(cfg.Fps), 1u);
	if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(in_type.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1u, 1u);
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(cfg.Width));
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
	if (FAILED(hr)) { err = Format_Hresult_Error("Configure NV12 input type", hr); return(false); }

	hr = writer->SetInputMediaType(out_video_index, in_type.Get(), nullptr);
	if (FAILED(hr)) { err = Format_Hresult_Error("IMFSinkWriter::SetInputMediaType(NV12)", hr); return(false); }
	return(true);
}

bool Configure_Audio_Streams(
	IMFSinkWriter * writer,
	ClipEncoderConfig const & cfg,
	DWORD & out_audio_index,
	std::string & err)
{
	int const bitrate = (cfg.AudioBitrate == 96000 || cfg.AudioBitrate == 128000 || cfg.AudioBitrate == 160000 || cfg.AudioBitrate == 192000)
		? cfg.AudioBitrate : 160000;

	ComPtr<IMFMediaType> out_type;
	HRESULT hr = MFCreateMediaType(&out_type);
	if (FAILED(hr)) { err = Format_Hresult_Error("MFCreateMediaType(audio out)", hr); return(false); }

	hr = out_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
	if (SUCCEEDED(hr)) hr = out_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16u);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(cfg.AudioSampleRate));
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(cfg.AudioChannels));
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, static_cast<UINT32>(bitrate / 8));
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0u);
	if (SUCCEEDED(hr)) hr = out_type->SetUINT32(MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29u);
	if (FAILED(hr)) { err = Format_Hresult_Error("Configure AAC output type", hr); return(false); }

	hr = writer->AddStream(out_type.Get(), &out_audio_index);
	if (FAILED(hr)) { err = Format_Hresult_Error("IMFSinkWriter::AddStream(AAC)", hr); return(false); }

	ComPtr<IMFMediaType> in_type;
	hr = MFCreateMediaType(&in_type);
	if (FAILED(hr)) { err = Format_Hresult_Error("MFCreateMediaType(audio in)", hr); return(false); }

	UINT32 const block_align = static_cast<UINT32>(cfg.AudioChannels * 2);
	UINT32 const avg_bytes = static_cast<UINT32>(cfg.AudioSampleRate) * block_align;
	hr = in_type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
	if (SUCCEEDED(hr)) hr = in_type->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16u);
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(cfg.AudioSampleRate));
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(cfg.AudioChannels));
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, block_align);
	if (SUCCEEDED(hr)) hr = in_type->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, avg_bytes);
	if (FAILED(hr)) { err = Format_Hresult_Error("Configure PCM input type", hr); return(false); }

	hr = writer->SetInputMediaType(out_audio_index, in_type.Get(), nullptr);
	if (FAILED(hr)) { err = Format_Hresult_Error("IMFSinkWriter::SetInputMediaType(PCM)", hr); return(false); }
	return(true);
}

}	// namespace


bool ClipEncoder_Probe_Hardware_H264(void)
{
	static std::once_flag once;
	static bool has_hw = false;
	std::call_once(once, []() {
		HRESULT const com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		bool const com_owned = SUCCEEDED(com_hr);
		if (FAILED(com_hr) && com_hr != RPC_E_CHANGED_MODE) {
			return;
		}
		if (SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
			MFT_REGISTER_TYPE_INFO out_info = { MFMediaType_Video, MFVideoFormat_H264 };
			IMFActivate ** activates = nullptr;
			UINT32 count = 0;
			HRESULT const hr = MFTEnumEx(
				MFT_CATEGORY_VIDEO_ENCODER,
				MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER,
				nullptr,
				&out_info,
				&activates,
				&count);
			if (SUCCEEDED(hr) && activates != nullptr) {
				has_hw = (count > 0);
				for (UINT32 i = 0; i < count; ++i) {
					if (activates[i] != nullptr) {
						activates[i]->Release();
					}
				}
				CoTaskMemFree(activates);
			}
			MFShutdown();
		}
		if (com_owned) {
			CoUninitialize();
		}
	});
	return(has_hw);
}


bool ClipEncoder_Check_Disk_Space(char const * dir_or_file, std::uint64_t min_free_bytes, std::uint64_t * out_free_bytes)
{
	if (out_free_bytes != nullptr) {
		*out_free_bytes = 0;
	}
	if (dir_or_file == nullptr || dir_or_file[0] == '\0') {
		return(false);
	}
	std::error_code ec;
	std::filesystem::path probe(dir_or_file);
	if (!std::filesystem::is_directory(probe, ec)) {
		probe = probe.parent_path();
	}
	if (probe.empty()) {
		probe = std::filesystem::current_path(ec);
	}
	while (!probe.empty() && !std::filesystem::exists(probe, ec)) {
		std::filesystem::path parent = probe.parent_path();
		if (parent == probe) {
			break;
		}
		probe = std::move(parent);
	}
	std::wstring const wide = probe.wstring();
	if (wide.empty()) {
		return(false);
	}
	ULARGE_INTEGER avail = {};
	if (GetDiskFreeSpaceExW(wide.c_str(), &avail, nullptr, nullptr) == FALSE) {
		return(false);
	}
	if (out_free_bytes != nullptr) {
		*out_free_bytes = avail.QuadPart;
	}
	return(avail.QuadPart >= min_free_bytes);
}


int ClipEncoder_Cleanup_Orphaned_Parts(char const * clips_dir)
{
	if (clips_dir == nullptr || clips_dir[0] == '\0') {
		return(0);
	}
	std::lock_guard<std::mutex> guard(Manifest_Lock());
	std::error_code ec;
	std::filesystem::path const dir_path(clips_dir);
	std::filesystem::path const manifest = dir_path / ORPHAN_MANIFEST_NAME;
	if (!std::filesystem::exists(manifest, ec)) {
		return(0);
	}

	std::vector<std::string> listed;
	{
		std::ifstream in(manifest, std::ios::binary);
		std::string line;
		while (std::getline(in, line)) {
			while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) {
				line.pop_back();
			}
			if (ClipPacing::Is_Safe_Owned_Part_Basename(line)) {
				listed.push_back(line);
			}
		}
	}

	int removed = 0;
	for (std::string const & base : listed) {
		std::filesystem::path const target = dir_path / base;
		if (std::filesystem::is_regular_file(target, ec)) {
			if (std::filesystem::remove(target, ec) && !ec) {
				removed++;
			}
		}
	}
	std::filesystem::remove(manifest, ec);
	return(removed);
}


void ClipEncoder_Track_Active_Part(char const * clips_dir, char const * part_basename, bool add)
{
	if (clips_dir == nullptr || part_basename == nullptr) {
		return;
	}
	Update_Active_Part_Manifest(clips_dir, part_basename, add);
}


bool ClipEncoder_Ensure_Faststart_File(char const * path)
{
	if (path == nullptr || path[0] == '\0') {
		return(false);
	}
	ClipPacing::Mp4LayoutInfo const info = ClipPacing::Inspect_Mp4_File(path);
	if (!info.Valid) {
		return(false);
	}
	if (info.MoovBeforeMdat) {
		return(true);
	}
	if (info.MoovSize > 64ull * 1024ull * 1024ull) {
		return(false);
	}

	std::string const tmp_path = std::string(path) + ".fs";
	{
		std::ifstream in(path, std::ios::binary | std::ios::ate);
		if (!in) {
			return(false);
		}
		std::uint64_t const total_size = static_cast<std::uint64_t>(in.tellg());
		std::vector<std::uint8_t> moov(static_cast<std::size_t>(info.MoovSize));
		in.seekg(static_cast<std::streamoff>(info.MoovOffset), std::ios::beg);
		if (!in.read(reinterpret_cast<char *>(moov.data()), static_cast<std::streamsize>(moov.size()))) {
			return(false);
		}
		if (!ClipPacing::Detail::Patch_Moov_Chunk_Offsets(moov.data(), moov.size(), info.MdatOffset, info.MoovOffset, info.MoovSize)) {
			return(false);
		}

		std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
		if (!out) {
			return(false);
		}
		bool ok = Stream_Copy_Bytes(in, out, 0, info.MdatOffset);
		if (ok) {
			ok = static_cast<bool>(out.write(reinterpret_cast<char const *>(moov.data()), static_cast<std::streamsize>(moov.size())));
		}
		if (ok) {
			ok = Stream_Copy_Bytes(in, out, info.MdatOffset, info.MoovOffset - info.MdatOffset);
		}
		if (ok && info.MoovOffset + info.MoovSize < total_size) {
			ok = Stream_Copy_Bytes(in, out, info.MoovOffset + info.MoovSize, total_size - (info.MoovOffset + info.MoovSize));
		}
		out.flush();
		if (!ok || !out.good()) {
			out.close();
			DeleteFileW(To_Wide_Path(tmp_path).c_str());
			return(false);
		}
	}

	std::wstring const tmp_w = To_Wide_Path(tmp_path);
	std::wstring const dst_w = To_Wide_Path(path);
	if (MoveFileExW(tmp_w.c_str(), dst_w.c_str(), MOVEFILE_REPLACE_EXISTING) == FALSE) {
		DeleteFileW(tmp_w.c_str());
		return(false);
	}
	return(true);
}


struct ClipEncoder::Impl
{
	ClipEncoderConfig Config;
	ClipEncoderStats Stats;
	std::string PartPath;
	std::string PartBasename;
	bool ComOwned = false;
	bool MfStarted = false;
	bool Open = false;
	DWORD VideoStream = 0;
	DWORD AudioStream = 0;
	bool HasAudio = false;
	ComPtr<IMFByteStream> ByteStream;
	ComPtr<IMFSinkWriter> Writer;

	void Shutdown_Runtime(void)
	{
		Writer.Reset();
		ByteStream.Reset();
		if (MfStarted) {
			MFShutdown();
			MfStarted = false;
		}
		if (ComOwned) {
			CoUninitialize();
			ComOwned = false;
		}
		Open = false;
	}

	bool Try_Create_Writer(bool enable_hw, std::wstring const & part_w, std::string & err)
	{
		Writer.Reset();
		ByteStream.Reset();
		HasAudio = false;

		HRESULT hr = MFCreateFile(MF_ACCESSMODE_READWRITE, MF_OPENMODE_DELETE_IF_EXIST, MF_FILEFLAGS_NONE, part_w.c_str(), &ByteStream);
		if (FAILED(hr)) {
			err = Format_Hresult_Error("MFCreateFile(.mp4.part)", hr);
			return(false);
		}

		ComPtr<IMFAttributes> attrs;
		hr = MFCreateAttributes(&attrs, 4);
		if (FAILED(hr)) {
			err = Format_Hresult_Error("MFCreateAttributes", hr);
			return(false);
		}
		attrs->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
		attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, enable_hw ? TRUE : FALSE);
#ifdef MF_MPEG4SINK_MOOV_BEFORE_MDAT
		attrs->SetUINT32(MF_MPEG4SINK_MOOV_BEFORE_MDAT, TRUE);
#endif
		attrs->SetUINT32(MF_LOW_LATENCY, FALSE);

		// Pass ".mp4" URL hint alongside our seekable .mp4.part byte stream so MF selects MPEG-4 cleanly.
		hr = MFCreateSinkWriterFromURL(L"clip.mp4", ByteStream.Get(), attrs.Get(), &Writer);
		if (FAILED(hr)) {
			err = Format_Hresult_Error("MFCreateSinkWriterFromURL", hr);
			return(false);
		}

		if (!Configure_Video_Streams(Writer.Get(), Config, VideoStream, err)) {
			return(false);
		}
		if (Config.IncludeAudio) {
			if (!Configure_Audio_Streams(Writer.Get(), Config, AudioStream, err)) {
				return(false);
			}
			HasAudio = true;
		}
		hr = Writer->BeginWriting();
		if (FAILED(hr)) {
			err = Format_Hresult_Error("IMFSinkWriter::BeginWriting", hr);
			return(false);
		}
		return(true);
	}
};


ClipEncoder::ClipEncoder(void) : Data(std::make_unique<Impl>()) {}


ClipEncoder::~ClipEncoder(void)
{
	Abort();
}


bool ClipEncoder::Open(ClipEncoderConfig const & config, std::string * out_error)
{
	Abort();
	Data->Config = config;
	Data->Stats = {};

	auto fail = [&](std::string const & msg) -> bool {
		Data->Stats.FailureReason = msg;
		if (out_error != nullptr) {
			*out_error = msg;
		}
		Abort();
		return(false);
	};

	if (config.OutputPath.empty()) {
		return(fail("Clip output path is empty."));
	}
	if (config.Width < 64 || config.Height < 64 || (config.Width & 1) != 0 || (config.Height & 1) != 0) {
		return(fail("Clip dimensions must be even and at least 64x64."));
	}
	if (config.Fps <= 0 || config.Fps > 120) {
		return(fail("Clip frame rate is invalid."));
	}

	std::error_code ec;
	std::filesystem::path const out_path(config.OutputPath);
	std::filesystem::path const parent = out_path.parent_path();
	if (!parent.empty()) {
		std::filesystem::create_directories(parent, ec);
		if (ec || !std::filesystem::is_directory(parent, ec)) {
			return(fail("Could not create Clips folder."));
		}
	}

	if (config.MinFreeDiskBytes > 0 && !ClipEncoder_Check_Disk_Space(config.OutputPath.c_str(), config.MinFreeDiskBytes)) {
		Data->Stats.LowDiskTriggered = true;
		return(fail("Not enough free disk space to record a clip."));
	}

	HRESULT const com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	if (SUCCEEDED(com_hr)) {
		Data->ComOwned = true;
	} else if (com_hr != RPC_E_CHANGED_MODE) {
		return(fail(Format_Hresult_Error("COM initialization failed", com_hr)));
	}

	HRESULT const mf_hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
	if (FAILED(mf_hr)) {
		return(fail("Windows Media Foundation is unavailable (install Media Feature Pack on Windows N)."));
	}
	Data->MfStarted = true;

	Data->PartPath = ClipPacing::Part_Path_For(config.OutputPath);
	Data->PartBasename = std::filesystem::path(Data->PartPath).filename().string();
	if (!config.ClipsDir.empty()) {
		Update_Active_Part_Manifest(config.ClipsDir, Data->PartBasename, true);
	}

	std::wstring const part_w = To_Wide_Path(Data->PartPath);
	std::string err;
	bool opened = false;
	bool used_hw = false;
	if (config.PreferHardware && ClipEncoder_Probe_Hardware_H264()) {
		if (Data->Try_Create_Writer(true, part_w, err)) {
			opened = true;
			used_hw = true;
		}
	}
	if (!opened) {
		std::string sw_err;
		if (Data->Try_Create_Writer(false, part_w, sw_err)) {
			opened = true;
			used_hw = false;
		} else {
			err = sw_err.empty() ? err : sw_err;
		}
	}
	if (!opened) {
		return(fail(err.empty() ? "Video encoder initialization failed." : err));
	}

	Data->Stats.UsedHardwareEncoder = used_hw;
	Data->Open = true;
	return(true);
}


bool ClipEncoder::Write_Video_Nv12(std::uint8_t const * nv12_data, std::size_t nv12_bytes, std::int64_t pts_hns, std::int64_t duration_hns)
{
	if (!Data->Open || !Data->Writer || nv12_data == nullptr) {
		return(false);
	}
	std::size_t const expected = static_cast<std::size_t>(Data->Config.Width) * static_cast<std::size_t>(Data->Config.Height) * 3u / 2u;
	if (nv12_bytes < expected) {
		return(false);
	}

	// Periodic free-space check once per second so a filling drive stops cleanly and saves what was recorded.
	if (Data->Config.MinFreeDiskBytes > 0
		&& Data->Stats.VideoFramesWritten > 0
		&& (Data->Stats.VideoFramesWritten % static_cast<std::uint64_t>(std::max(1, Data->Config.Fps))) == 0) {
		if (!ClipEncoder_Check_Disk_Space(Data->PartPath.c_str(), Data->Config.MinFreeDiskBytes)) {
			Data->Stats.LowDiskTriggered = true;
			Data->Stats.FailureReason = "Low disk space while recording clip.";
			return(false);
		}
	}

	ComPtr<IMFMediaBuffer> buffer;
	HRESULT hr = MFCreateMemoryBuffer(static_cast<DWORD>(expected), &buffer);
	if (FAILED(hr)) {
		Data->Stats.FailureReason = Format_Hresult_Error("MFCreateMemoryBuffer(video)", hr);
		return(false);
	}
	BYTE * dst = nullptr;
	hr = buffer->Lock(&dst, nullptr, nullptr);
	if (FAILED(hr) || dst == nullptr) {
		Data->Stats.FailureReason = Format_Hresult_Error("IMFMediaBuffer::Lock(video)", hr);
		return(false);
	}
	std::memcpy(dst, nv12_data, expected);
	buffer->Unlock();
	buffer->SetCurrentLength(static_cast<DWORD>(expected));

	ComPtr<IMFSample> sample;
	hr = MFCreateSample(&sample);
	if (FAILED(hr)) {
		Data->Stats.FailureReason = Format_Hresult_Error("MFCreateSample(video)", hr);
		return(false);
	}
	sample->AddBuffer(buffer.Get());
	sample->SetSampleTime(pts_hns);
	sample->SetSampleDuration(duration_hns > 0 ? duration_hns : (ClipPacing::HNS_PER_SECOND / Data->Config.Fps));

	hr = Data->Writer->WriteSample(Data->VideoStream, sample.Get());
	if (FAILED(hr)) {
		Data->Stats.FailureReason = Format_Hresult_Error("IMFSinkWriter::WriteSample(video)", hr);
		return(false);
	}
	Data->Stats.VideoFramesWritten++;
	return(true);
}


bool ClipEncoder::Write_Audio_Pcm_S16(std::int16_t const * pcm_data, std::size_t frame_count, std::int64_t pts_hns)
{
	if (!Data->Open || !Data->Writer || !Data->HasAudio || pcm_data == nullptr || frame_count == 0) {
		return(false);
	}
	std::size_t const bytes = frame_count * static_cast<std::size_t>(Data->Config.AudioChannels) * sizeof(std::int16_t);
	ComPtr<IMFMediaBuffer> buffer;
	HRESULT hr = MFCreateMemoryBuffer(static_cast<DWORD>(bytes), &buffer);
	if (FAILED(hr)) {
		Data->Stats.FailureReason = Format_Hresult_Error("MFCreateMemoryBuffer(audio)", hr);
		return(false);
	}
	BYTE * dst = nullptr;
	hr = buffer->Lock(&dst, nullptr, nullptr);
	if (FAILED(hr) || dst == nullptr) {
		Data->Stats.FailureReason = Format_Hresult_Error("IMFMediaBuffer::Lock(audio)", hr);
		return(false);
	}
	std::memcpy(dst, pcm_data, bytes);
	buffer->Unlock();
	buffer->SetCurrentLength(static_cast<DWORD>(bytes));

	ComPtr<IMFSample> sample;
	hr = MFCreateSample(&sample);
	if (FAILED(hr)) {
		Data->Stats.FailureReason = Format_Hresult_Error("MFCreateSample(audio)", hr);
		return(false);
	}
	sample->AddBuffer(buffer.Get());
	sample->SetSampleTime(pts_hns);
	std::int64_t const dur_hns = (static_cast<std::int64_t>(frame_count) * ClipPacing::HNS_PER_SECOND) / static_cast<std::int64_t>(Data->Config.AudioSampleRate);
	sample->SetSampleDuration(dur_hns);

	hr = Data->Writer->WriteSample(Data->AudioStream, sample.Get());
	if (FAILED(hr)) {
		Data->Stats.FailureReason = Format_Hresult_Error("IMFSinkWriter::WriteSample(audio)", hr);
		return(false);
	}
	Data->Stats.AudioFramesWritten += frame_count;
	return(true);
}


bool ClipEncoder::Write_Audio_Float32(float const * interleaved, std::size_t frame_count, std::int64_t pts_hns)
{
	if (interleaved == nullptr || frame_count == 0) {
		return(false);
	}
	std::size_t const samples = frame_count * static_cast<std::size_t>(Data->Config.AudioChannels);
	std::vector<std::int16_t> pcm(samples);
	for (std::size_t i = 0; i < samples; ++i) {
		float const v = std::clamp(interleaved[i], -1.0f, 1.0f);
		int const scaled = static_cast<int>(std::lround(v * 32767.0f));
		pcm[i] = static_cast<std::int16_t>(std::clamp(scaled, -32768, 32767));
	}
	return(Write_Audio_Pcm_S16(pcm.data(), frame_count, pts_hns));
}


bool ClipEncoder::Finalize(std::string * out_error)
{
	if (!Data->Open) {
		return(false);
	}
	HRESULT const hr = Data->Writer ? Data->Writer->Finalize() : E_UNEXPECTED;
	std::string const part_path = Data->PartPath;
	std::string const final_path = Data->Config.OutputPath;
	std::string const clips_dir = Data->Config.ClipsDir;
	std::string const part_base = Data->PartBasename;

	// Close the sink writer and file stream before faststart inspection and atomic rename.
	Data->Shutdown_Runtime();

	auto cleanup_part = [&]() {
		if (!part_path.empty()) {
			DeleteFileW(To_Wide_Path(part_path).c_str());
		}
		if (!clips_dir.empty()) {
			Update_Active_Part_Manifest(clips_dir, part_base, false);
		}
		Data->PartPath.clear();
		Data->PartBasename.clear();
	};

	if (FAILED(hr) || Data->Stats.VideoFramesWritten == 0) {
		std::string const msg = FAILED(hr) ? Format_Hresult_Error("IMFSinkWriter::Finalize", hr) : "No video frames were captured.";
		Data->Stats.FailureReason = msg;
		if (out_error != nullptr) {
			*out_error = msg;
		}
		cleanup_part();
		return(false);
	}

	if (!ClipEncoder_Ensure_Faststart_File(part_path.c_str())) {
		std::string const msg = "Failed to verify or apply MP4 faststart layout.";
		Data->Stats.FailureReason = msg;
		if (out_error != nullptr) {
			*out_error = msg;
		}
		cleanup_part();
		return(false);
	}

	std::wstring const part_w = To_Wide_Path(part_path);
	std::wstring const final_w = To_Wide_Path(final_path);
	if (MoveFileExW(part_w.c_str(), final_w.c_str(), MOVEFILE_REPLACE_EXISTING) == FALSE) {
		std::string const msg = "Failed to rename finalized clip file.";
		Data->Stats.FailureReason = msg;
		if (out_error != nullptr) {
			*out_error = msg;
		}
		cleanup_part();
		return(false);
	}

	if (!clips_dir.empty()) {
		Update_Active_Part_Manifest(clips_dir, part_base, false);
	}
	Data->PartPath.clear();
	Data->PartBasename.clear();
	Data->Stats.FinalizedOk = true;
	return(true);
}


void ClipEncoder::Abort(void)
{
	std::string const part_path = Data->PartPath;
	std::string const clips_dir = Data->Config.ClipsDir;
	std::string const part_base = Data->PartBasename;

	Data->Shutdown_Runtime();

	if (!part_path.empty()) {
		DeleteFileW(To_Wide_Path(part_path).c_str());
	}
	if (!clips_dir.empty() && !part_base.empty()) {
		Update_Active_Part_Manifest(clips_dir, part_base, false);
	}
	Data->PartPath.clear();
	Data->PartBasename.clear();
}


bool ClipEncoder::Is_Open(void) const
{
	return(Data->Open);
}


bool ClipEncoder::Is_Low_Disk(void) const
{
	return(Data->Stats.LowDiskTriggered);
}


ClipEncoderStats ClipEncoder::Get_Stats(void) const
{
	return(Data->Stats);
}
