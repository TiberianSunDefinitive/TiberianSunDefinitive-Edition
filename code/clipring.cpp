/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "clipring.h"
#include "clipencoder.h"

#include <windows.h>
#include <codecapi.h>
#include <icodecapi.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfreadwrite.h>
#include <mftransform.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "mf.lib")
#pragma comment(lib, "ole32.lib")

namespace ClipRing {
namespace {

template <typename T>
class ComPtr
{
	public:
		ComPtr(void) : Ptr(nullptr) {}
		~ComPtr(void) { Reset(); }
		ComPtr(ComPtr const &) = delete;
		ComPtr & operator=(ComPtr const &) = delete;
		ComPtr(ComPtr && other) noexcept : Ptr(other.Ptr) { other.Ptr = nullptr; }
		ComPtr & operator=(ComPtr && other) noexcept
		{
			if (this != std::addressof(other)) {
				Reset();
				Ptr = other.Ptr;
				other.Ptr = nullptr;
			}
			return(*this);
		}
		void Reset(void) { if (Ptr != nullptr) { Ptr->Release(); Ptr = nullptr; } }
		void Attach(T * p) { Reset(); Ptr = p; }
		T ** operator&(void) { Reset(); return(&Ptr); }
		T * operator->(void) const { return(Ptr); }
		T * Get(void) const { return(Ptr); }
		T * Detach(void) { T * p = Ptr; Ptr = nullptr; return(p); }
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

std::string Format_Hr(char const * stage, HRESULT hr)
{
	char buf[192];
	std::snprintf(buf, sizeof(buf), "%s (0x%08X)", stage != nullptr ? stage : "Media Foundation error", static_cast<unsigned>(hr));
	return(std::string(buf));
}

bool Extract_Blob(IMFAttributes * attrs, REFGUID key, std::vector<std::uint8_t> & out)
{
	if (attrs == nullptr) {
		return(false);
	}
	UINT32 blob_size = 0;
	if (FAILED(attrs->GetBlobSize(key, &blob_size)) || blob_size == 0) {
		return(false);
	}
	std::vector<std::uint8_t> tmp(blob_size);
	if (FAILED(attrs->GetBlob(key, tmp.data(), blob_size, nullptr))) {
		return(false);
	}
	out = std::move(tmp);
	return(true);
}

bool Build_H264_Media_Type(VideoStreamFormat const & fmt, IMFMediaType ** out_type)
{
	ComPtr<IMFMediaType> mt;
	HRESULT hr = MFCreateMediaType(&mt);
	if (FAILED(hr)) return(false);
	hr = mt->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
	if (SUCCEEDED(hr)) hr = mt->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AVG_BITRATE, static_cast<UINT32>(fmt.VideoBitrate));
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
	if (SUCCEEDED(hr)) hr = MFSetAttributeSize(mt.Get(), MF_MT_FRAME_SIZE, static_cast<UINT32>(fmt.Width), static_cast<UINT32>(fmt.Height));
	if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(mt.Get(), MF_MT_FRAME_RATE, static_cast<UINT32>(fmt.Fps), 1u);
	if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(mt.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1u, 1u);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
	if (SUCCEEDED(hr) && !fmt.SequenceHeader.empty()) {
		hr = mt->SetBlob(MF_MT_MPEG_SEQUENCE_HEADER, fmt.SequenceHeader.data(), static_cast<UINT32>(fmt.SequenceHeader.size()));
	}
	if (FAILED(hr)) return(false);
	*out_type = mt.Detach();
	return(true);
}

bool Build_Nv12_Media_Type(int width, int height, int fps, IMFMediaType ** out_type)
{
	ComPtr<IMFMediaType> mt;
	HRESULT hr = MFCreateMediaType(&mt);
	if (FAILED(hr)) return(false);
	hr = mt->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
	if (SUCCEEDED(hr)) hr = mt->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
	if (SUCCEEDED(hr)) hr = MFSetAttributeSize(mt.Get(), MF_MT_FRAME_SIZE, static_cast<UINT32>(width), static_cast<UINT32>(height));
	if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(mt.Get(), MF_MT_FRAME_RATE, static_cast<UINT32>(fps), 1u);
	if (SUCCEEDED(hr)) hr = MFSetAttributeRatio(mt.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1u, 1u);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_DEFAULT_STRIDE, static_cast<UINT32>(width));
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_VIDEO_PRIMARIES, MFVideoPrimaries_BT709);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_TRANSFER_FUNCTION, MFVideoTransFunc_709);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, MFNominalRange_16_235);
	if (FAILED(hr)) return(false);
	*out_type = mt.Detach();
	return(true);
}

bool Build_Pcm_Media_Type(int sample_rate, int channels, IMFMediaType ** out_type)
{
	ComPtr<IMFMediaType> mt;
	HRESULT hr = MFCreateMediaType(&mt);
	if (FAILED(hr)) return(false);
	UINT32 const block_align = static_cast<UINT32>(channels * 2);
	UINT32 const avg_bytes = static_cast<UINT32>(sample_rate) * block_align;
	hr = mt->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
	if (SUCCEEDED(hr)) hr = mt->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16u);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(sample_rate));
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(channels));
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_BLOCK_ALIGNMENT, block_align);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, avg_bytes);
	if (FAILED(hr)) return(false);
	*out_type = mt.Detach();
	return(true);
}

bool Build_Aac_Media_Type(AudioStreamFormat const & fmt, IMFMediaType ** out_type)
{
	int const bitrate = (fmt.Bitrate == 96000 || fmt.Bitrate == 128000 || fmt.Bitrate == 160000 || fmt.Bitrate == 192000)
		? fmt.Bitrate : 160000;
	ComPtr<IMFMediaType> mt;
	HRESULT hr = MFCreateMediaType(&mt);
	if (FAILED(hr)) return(false);
	hr = mt->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
	if (SUCCEEDED(hr)) hr = mt->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_AAC);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16u);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, static_cast<UINT32>(fmt.SampleRate));
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_NUM_CHANNELS, static_cast<UINT32>(fmt.Channels));
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AUDIO_AVG_BYTES_PER_SECOND, static_cast<UINT32>(bitrate / 8));
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AAC_PAYLOAD_TYPE, 0u);
	if (SUCCEEDED(hr)) hr = mt->SetUINT32(MF_MT_AAC_AUDIO_PROFILE_LEVEL_INDICATION, 0x29u);
	if (SUCCEEDED(hr) && !fmt.UserData.empty()) {
		hr = mt->SetBlob(MF_MT_USER_DATA, fmt.UserData.data(), static_cast<UINT32>(fmt.UserData.size()));
	}
	if (FAILED(hr)) return(false);
	*out_type = mt.Detach();
	return(true);
}

// Timeout-safe event pump for asynchronous hardware H.264 MFTs.
class AsyncMftEventPump final : public IMFAsyncCallback
{
	public:
		explicit AsyncMftEventPump(IMFMediaEventGenerator * gen)
			: Gen(gen)
		{
			if (Gen != nullptr) {
				Gen->AddRef();
			}
		}

		~AsyncMftEventPump(void)
		{
			if (Gen != nullptr) {
				Gen->Release();
				Gen = nullptr;
			}
		}

		HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void ** ppv) override
		{
			if (ppv == nullptr) return(E_POINTER);
			if (riid == __uuidof(IUnknown) || riid == __uuidof(IMFAsyncCallback)) {
				*ppv = static_cast<IMFAsyncCallback *>(this);
				AddRef();
				return(S_OK);
			}
			*ppv = nullptr;
			return(E_NOINTERFACE);
		}

		ULONG STDMETHODCALLTYPE AddRef(void) override
		{
			return(static_cast<ULONG>(RefCount.fetch_add(1, std::memory_order_relaxed) + 1));
		}

		ULONG STDMETHODCALLTYPE Release(void) override
		{
			ULONG const n = static_cast<ULONG>(RefCount.fetch_sub(1, std::memory_order_acq_rel) - 1);
			if (n == 0) {
				delete this;
			}
			return(n);
		}

		HRESULT STDMETHODCALLTYPE GetParameters(DWORD *, DWORD *) override
		{
			return(E_NOTIMPL);
		}

		HRESULT STDMETHODCALLTYPE Invoke(IMFAsyncResult * result) override
		{
			ComPtr<IMFMediaEvent> ev;
			IMFMediaEventGenerator * gen = nullptr;
			{
				std::lock_guard<std::mutex> lock(Lock);
				if (Stopping || Gen == nullptr) {
					return(S_OK);
				}
				gen = Gen;
			}
			HRESULT hr = gen->EndGetEvent(result, &ev);
			if (FAILED(hr) || !ev) {
				std::lock_guard<std::mutex> lock(Lock);
				Failed = true;
				Cv.notify_all();
				return(S_OK);
			}
			MediaEventType met = MEUnknown;
			ev->GetType(&met);
			HRESULT status = S_OK;
			ev->GetStatus(&status);

			bool rearm = false;
			{
				std::lock_guard<std::mutex> lock(Lock);
				if (FAILED(status)) {
					Failed = true;
				} else if (met == METransformNeedInput) {
					NeedInputCount++;
				} else if (met == METransformHaveOutput) {
					HaveOutputCount++;
				} else if (met == METransformDrainComplete) {
					DrainComplete = true;
				} else if (met == MEError) {
					Failed = true;
				}
				rearm = !Stopping && !Failed;
				Cv.notify_all();
			}
			if (rearm) {
				HRESULT const next_hr = gen->BeginGetEvent(this, nullptr);
				if (FAILED(next_hr)) {
					std::lock_guard<std::mutex> lock(Lock);
					Failed = true;
					Cv.notify_all();
				}
			}
			return(S_OK);
		}

		bool Start(void)
		{
			if (Gen == nullptr) return(false);
			return(SUCCEEDED(Gen->BeginGetEvent(this, nullptr)));
		}

		void Stop(void)
		{
			std::lock_guard<std::mutex> lock(Lock);
			Stopping = true;
			Cv.notify_all();
		}

		std::mutex Lock;
		std::condition_variable Cv;
		int NeedInputCount = 0;
		int HaveOutputCount = 0;
		bool DrainComplete = false;
		bool Failed = false;
		bool Stopping = false;

	private:
		std::atomic<long> RefCount{1};
		IMFMediaEventGenerator * Gen = nullptr;
};

void Configure_H264_Codec_Api(IMFTransform * mft, int fps, int bitrate)
{
	if (mft == nullptr) return;
	ComPtr<ICodecAPI> api;
	if (FAILED(mft->QueryInterface(IID_PPV_ARGS(&api))) || !api) {
		return;
	}
	VARIANT v = {};
	v.vt = VT_UI4;
	v.ulVal = static_cast<ULONG>(std::max(1, fps));
	api->SetValue(&CODECAPI_AVEncMPVGOPSize, &v);
	v.ulVal = 0u;
	api->SetValue(&CODECAPI_AVEncMPVDefaultBPictureCount, &v);
	v.ulVal = static_cast<ULONG>(std::max(500000, bitrate));
	api->SetValue(&CODECAPI_AVEncCommonMeanBitRate, &v);
}

void Force_H264_Keyframe(IMFTransform * mft)
{
	if (mft == nullptr) return;
	ComPtr<ICodecAPI> api;
	if (FAILED(mft->QueryInterface(IID_PPV_ARGS(&api))) || !api) {
		return;
	}
	VARIANT v = {};
	v.vt = VT_UI4;
	v.ulVal = 1u;
	api->SetValue(&CODECAPI_AVEncVideoForceKeyFrame, &v);
}

bool Allocate_Output_Sample(MFT_OUTPUT_STREAM_INFO const & osi, IMFSample ** out_sample)
{
	*out_sample = nullptr;
	if ((osi.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0) {
		return(true);
	}
	DWORD const bytes = std::max<DWORD>(osi.cbSize, 1024u * 1024u);
	ComPtr<IMFMediaBuffer> buf;
	if (FAILED(MFCreateMemoryBuffer(bytes, &buf))) {
		return(false);
	}
	ComPtr<IMFSample> sample;
	if (FAILED(MFCreateSample(&sample))) {
		return(false);
	}
	if (FAILED(sample->AddBuffer(buf.Get()))) {
		return(false);
	}
	*out_sample = sample.Detach();
	return(true);
}

bool Build_Sample_From_Bytes(std::uint8_t const * data, std::size_t bytes, std::int64_t pts_hns, std::int64_t dur_hns, bool clean_point, IMFSample ** out_sample)
{
	*out_sample = nullptr;
	if (data == nullptr || bytes == 0) {
		return(false);
	}
	ComPtr<IMFMediaBuffer> buf;
	if (FAILED(MFCreateMemoryBuffer(static_cast<DWORD>(bytes), &buf))) {
		return(false);
	}
	BYTE * dst = nullptr;
	if (FAILED(buf->Lock(&dst, nullptr, nullptr)) || dst == nullptr) {
		return(false);
	}
	std::memcpy(dst, data, bytes);
	buf->Unlock();
	buf->SetCurrentLength(static_cast<DWORD>(bytes));

	ComPtr<IMFSample> sample;
	if (FAILED(MFCreateSample(&sample))) {
		return(false);
	}
	if (FAILED(sample->AddBuffer(buf.Get()))) {
		return(false);
	}
	sample->SetSampleTime(pts_hns);
	if (dur_hns > 0) {
		sample->SetSampleDuration(dur_hns);
	}
	if (clean_point) {
		sample->SetUINT32(MFSampleExtension_CleanPoint, 1u);
	}
	*out_sample = sample.Detach();
	return(true);
}

}	// namespace


struct LiveRingEncoder::Impl
{
	RingEncoderConfig Config;
	VideoStreamFormat VideoFmt;
	AudioStreamFormat AudioFmt;

	bool ComOwned = false;
	bool MfStarted = false;
	bool Open = false;
	bool UsedHardware = false;
	bool VideoIsAsync = false;

	ComPtr<IMFActivate> VideoActivate;
	ComPtr<IMFTransform> VideoMft;
	ComPtr<IMFMediaEventGenerator> VideoEventGen;
	AsyncMftEventPump * VideoPump = nullptr;

	ComPtr<IMFActivate> AudioActivate;
	ComPtr<IMFTransform> AudioMft;
	bool HasAudio = false;

	std::uint64_t VideoFramesFed = 0;
	std::int64_t NextVideoOutPtsHns = 0;
	std::int64_t NextAudioOutPtsHns = 0;

	mutable std::mutex RingLock;
	PacketRing Ring;

	void Shutdown_Video_Mft(void)
	{
		if (VideoPump != nullptr) {
			VideoPump->Stop();
		}
		if (VideoMft) {
			VideoMft->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
		}
		if (VideoPump != nullptr) {
			VideoPump->Release();
			VideoPump = nullptr;
		}
		VideoEventGen.Reset();
		VideoMft.Reset();
		if (VideoActivate) {
			VideoActivate->ShutdownObject();
			VideoActivate.Reset();
		}
		VideoIsAsync = false;
		UsedHardware = false;
	}

	void Shutdown_Audio_Mft(void)
	{
		if (AudioMft) {
			AudioMft->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
		}
		AudioMft.Reset();
		if (AudioActivate) {
			AudioActivate->ShutdownObject();
			AudioActivate.Reset();
		}
		HasAudio = false;
	}

	void Shutdown_All(void)
	{
		Shutdown_Video_Mft();
		Shutdown_Audio_Mft();
		if (MfStarted) {
			MFShutdown();
			MfStarted = false;
		}
		if (ComOwned) {
			CoUninitialize();
			ComOwned = false;
		}
		Open = false;
		std::lock_guard<std::mutex> lock(RingLock);
		Ring.Clear();
	}

	void Refresh_Video_Sequence_Header(void)
	{
		if (!VideoMft) return;
		ComPtr<IMFMediaType> cur;
		if (SUCCEEDED(VideoMft->GetOutputCurrentType(0, &cur)) && cur) {
			std::vector<std::uint8_t> seq;
			if (Extract_Blob(cur.Get(), MF_MT_MPEG_SEQUENCE_HEADER, seq) && !seq.empty()) {
				std::lock_guard<std::mutex> lock(RingLock);
				VideoFmt.SequenceHeader = std::move(seq);
			}
		}
	}

	bool Try_Open_Video_Mft(bool hardware, std::string & err)
	{
		Shutdown_Video_Mft();

		MFT_REGISTER_TYPE_INFO out_info = { MFMediaType_Video, MFVideoFormat_H264 };
		UINT32 const flags = hardware
			? (MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_SORTANDFILTER)
			: (MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_LOCALMFT | MFT_ENUM_FLAG_SORTANDFILTER);

		IMFActivate ** activates = nullptr;
		UINT32 count = 0;
		HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, flags, nullptr, &out_info, &activates, &count);
		if (FAILED(hr) || activates == nullptr || count == 0) {
			err = hardware ? "No hardware H.264 MFT found." : "No software H.264 MFT found.";
			return(false);
		}

		bool ok = false;
		for (UINT32 i = 0; i < count && !ok; ++i) {
			if (activates[i] == nullptr) continue;

			ComPtr<IMFTransform> mft;
			hr = activates[i]->ActivateObject(IID_PPV_ARGS(&mft));
			if (FAILED(hr) || !mft) {
				err = Format_Hr("ActivateObject(H.264 MFT)", hr);
				continue;
			}

			bool is_async = false;
			ComPtr<IMFAttributes> mft_attrs;
			if (SUCCEEDED(mft->GetAttributes(&mft_attrs)) && mft_attrs) {
				UINT32 async_flag = 0;
				if (SUCCEEDED(mft_attrs->GetUINT32(MF_TRANSFORM_ASYNC, &async_flag)) && async_flag != 0) {
					is_async = true;
					hr = mft_attrs->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK, TRUE);
					if (FAILED(hr)) {
						err = Format_Hr("MF_TRANSFORM_ASYNC_UNLOCK", hr);
						activates[i]->ShutdownObject();
						continue;
					}
				}
			}

			Configure_H264_Codec_Api(mft.Get(), Config.Fps, Config.VideoBitrate);

			ComPtr<IMFMediaType> h264_out;
			ComPtr<IMFMediaType> nv12_in;
			if (!Build_H264_Media_Type(VideoFmt, &h264_out) || !Build_Nv12_Media_Type(Config.Width, Config.Height, Config.Fps, &nv12_in)) {
				err = "Failed to build H.264/NV12 media types.";
				activates[i]->ShutdownObject();
				continue;
			}

			hr = mft->SetOutputType(0, h264_out.Get(), 0);
			if (FAILED(hr)) {
				err = Format_Hr("H.264 MFT SetOutputType", hr);
				activates[i]->ShutdownObject();
				continue;
			}
			hr = mft->SetInputType(0, nv12_in.Get(), 0);
			if (FAILED(hr)) {
				err = Format_Hr("H.264 MFT SetInputType(NV12)", hr);
				activates[i]->ShutdownObject();
				continue;
			}

			Configure_H264_Codec_Api(mft.Get(), Config.Fps, Config.VideoBitrate);

			ComPtr<IMFMediaEventGenerator> gen;
			AsyncMftEventPump * pump = nullptr;
			if (is_async) {
				hr = mft->QueryInterface(IID_PPV_ARGS(&gen));
				if (FAILED(hr) || !gen) {
					err = Format_Hr("QueryInterface(IMFMediaEventGenerator)", hr);
					activates[i]->ShutdownObject();
					continue;
				}
				pump = new AsyncMftEventPump(gen.Get());
			}

			hr = mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
			if (SUCCEEDED(hr)) {
				hr = mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
			}
			if (FAILED(hr)) {
				err = Format_Hr("H.264 MFT start streaming", hr);
				if (pump != nullptr) pump->Release();
				activates[i]->ShutdownObject();
				continue;
			}
			if (pump != nullptr && !pump->Start()) {
				err = "Failed to start async H.264 MFT event pump.";
				pump->Release();
				activates[i]->ShutdownObject();
				continue;
			}

			activates[i]->AddRef();
			VideoActivate.Attach(activates[i]);
			VideoMft = std::move(mft);
			VideoEventGen = std::move(gen);
			VideoPump = pump;
			VideoIsAsync = is_async;
			UsedHardware = hardware;
			Refresh_Video_Sequence_Header();
			ok = true;
		}

		for (UINT32 i = 0; i < count; ++i) {
			if (activates[i] != nullptr) activates[i]->Release();
		}
		CoTaskMemFree(activates);
		return(ok);
	}

	bool Try_Open_Audio_Mft(std::string & err)
	{
		Shutdown_Audio_Mft();

		MFT_REGISTER_TYPE_INFO out_info = { MFMediaType_Audio, MFAudioFormat_AAC };
		UINT32 const flags = MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_LOCALMFT | MFT_ENUM_FLAG_SORTANDFILTER;

		IMFActivate ** activates = nullptr;
		UINT32 count = 0;
		HRESULT hr = MFTEnumEx(MFT_CATEGORY_AUDIO_ENCODER, flags, nullptr, &out_info, &activates, &count);
		if (FAILED(hr) || activates == nullptr || count == 0) {
			err = "No AAC encoder MFT found.";
			return(false);
		}

		bool ok = false;
		for (UINT32 i = 0; i < count && !ok; ++i) {
			if (activates[i] == nullptr) continue;

			ComPtr<IMFTransform> mft;
			hr = activates[i]->ActivateObject(IID_PPV_ARGS(&mft));
			if (FAILED(hr) || !mft) {
				err = Format_Hr("ActivateObject(AAC MFT)", hr);
				continue;
			}

			ComPtr<IMFMediaType> pcm_in;
			ComPtr<IMFMediaType> aac_out;
			if (!Build_Pcm_Media_Type(AudioFmt.SampleRate, AudioFmt.Channels, &pcm_in)
				|| !Build_Aac_Media_Type(AudioFmt, &aac_out)) {
				err = "Failed to build PCM/AAC media types.";
				activates[i]->ShutdownObject();
				continue;
			}

			// Microsoft AAC encoder MFT expects input type set before output type.
			hr = mft->SetInputType(0, pcm_in.Get(), 0);
			if (FAILED(hr)) {
				err = Format_Hr("AAC MFT SetInputType(PCM)", hr);
				activates[i]->ShutdownObject();
				continue;
			}
			hr = mft->SetOutputType(0, aac_out.Get(), 0);
			if (FAILED(hr)) {
				err = Format_Hr("AAC MFT SetOutputType(AAC)", hr);
				activates[i]->ShutdownObject();
				continue;
			}

			hr = mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
			if (SUCCEEDED(hr)) {
				hr = mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
			}
			if (FAILED(hr)) {
				err = Format_Hr("AAC MFT start streaming", hr);
				activates[i]->ShutdownObject();
				continue;
			}

			ComPtr<IMFMediaType> cur_out;
			if (SUCCEEDED(mft->GetOutputCurrentType(0, &cur_out)) && cur_out) {
				Extract_Blob(cur_out.Get(), MF_MT_USER_DATA, AudioFmt.UserData);
			}

			activates[i]->AddRef();
			AudioActivate.Attach(activates[i]);
			AudioMft = std::move(mft);
			AudioFmt.Present = true;
			HasAudio = true;
			ok = true;
		}

		for (UINT32 i = 0; i < count; ++i) {
			if (activates[i] != nullptr) activates[i]->Release();
		}
		CoTaskMemFree(activates);
		return(ok);
	}

	bool Consume_Video_Output_Sample(IMFSample * sample)
	{
		if (sample == nullptr) return(false);
		ComPtr<IMFMediaBuffer> buf;
		if (FAILED(sample->ConvertToContiguousBuffer(&buf)) || !buf) {
			return(false);
		}
		BYTE * src = nullptr;
		DWORD len = 0;
		if (FAILED(buf->Lock(&src, nullptr, &len)) || src == nullptr || len == 0) {
			if (src != nullptr) buf->Unlock();
			return(false);
		}

		EncodedVideoPacket pkt;
		pkt.Data.assign(src, src + len);
		buf->Unlock();

		LONGLONG pts = 0;
		LONGLONG dur = 0;
		std::int64_t const default_dur = ClipPacing::HNS_PER_SECOND / std::max(1, Config.Fps);
		if (SUCCEEDED(sample->GetSampleTime(&pts))) {
			pkt.PtsHns = pts;
			NextVideoOutPtsHns = pts + default_dur;
		} else {
			pkt.PtsHns = NextVideoOutPtsHns;
			NextVideoOutPtsHns += default_dur;
		}
		if (SUCCEEDED(sample->GetSampleDuration(&dur)) && dur > 0) {
			pkt.DurHns = dur;
		} else {
			pkt.DurHns = default_dur;
		}

		bool const clean_attr = (MFGetAttributeUINT32(sample, MFSampleExtension_CleanPoint, 0) != 0);
		AnnexBScanResult const scan = Scan_H264_AnnexB(pkt.Data.data(), pkt.Data.size());
		pkt.IsKeyframe = clean_attr || scan.HasIdr;

		std::lock_guard<std::mutex> lock(RingLock);
		if (VideoFmt.SequenceHeader.empty() && !scan.SpsPps.empty()) {
			VideoFmt.SequenceHeader = scan.SpsPps;
		}
		// Ensure every IDR keyframe starts cleanly with inline SPS+PPS if the encoder omitted them on later IDRs.
		if (pkt.IsKeyframe && scan.SpsPps.empty() && !VideoFmt.SequenceHeader.empty()) {
			std::vector<std::uint8_t> combined;
			combined.reserve(VideoFmt.SequenceHeader.size() + pkt.Data.size());
			combined.insert(combined.end(), VideoFmt.SequenceHeader.begin(), VideoFmt.SequenceHeader.end());
			combined.insert(combined.end(), pkt.Data.begin(), pkt.Data.end());
			pkt.Data = std::move(combined);
		}
		Ring.Push_Video(std::move(pkt));
		return(true);
	}

	bool Drain_One_Video_Output(bool & got_output)
	{
		got_output = false;
		if (!VideoMft) return(false);

		MFT_OUTPUT_STREAM_INFO osi = {};
		HRESULT hr = VideoMft->GetOutputStreamInfo(0, &osi);
		if (FAILED(hr)) return(false);

		ComPtr<IMFSample> out_sample;
		if (!Allocate_Output_Sample(osi, &out_sample)) {
			return(false);
		}

		MFT_OUTPUT_DATA_BUFFER odb = {};
		odb.dwStreamID = 0;
		odb.pSample = out_sample.Get();
		DWORD status = 0;
		hr = VideoMft->ProcessOutput(0, 1, &odb, &status);
		if (odb.pEvents != nullptr) {
			odb.pEvents->Release();
			odb.pEvents = nullptr;
		}
		if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) {
			return(true);
		}
		if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
			ComPtr<IMFMediaType> avail;
			if (SUCCEEDED(VideoMft->GetOutputAvailableType(0, 0, &avail)) && avail) {
				VideoMft->SetOutputType(0, avail.Get(), 0);
				Refresh_Video_Sequence_Header();
			}
			got_output = true;
			return(true);
		}
		if (FAILED(hr)) {
			return(false);
		}

		IMFSample * produced = odb.pSample;
		if (produced != nullptr) {
			Consume_Video_Output_Sample(produced);
			if (!out_sample) {
				produced->Release();
			}
			got_output = true;
		}
		return(true);
	}

	bool Drain_Video_Sync(void)
	{
		for (int iter = 0; iter < 16; ++iter) {
			bool got = false;
			if (!Drain_One_Video_Output(got)) {
				return(false);
			}
			if (!got) {
				break;
			}
		}
		return(true);
	}

	bool Drain_Video_Async_Pending(void)
	{
		if (VideoPump == nullptr) return(false);
		for (;;) {
			bool have_out = false;
			{
				std::lock_guard<std::mutex> lock(VideoPump->Lock);
				if (VideoPump->Failed) return(false);
				if (VideoPump->HaveOutputCount > 0) {
					VideoPump->HaveOutputCount--;
					have_out = true;
				}
			}
			if (!have_out) {
				return(true);
			}
			bool got = false;
			if (!Drain_One_Video_Output(got)) {
				return(false);
			}
		}
	}

	bool Encode_Video_Sample(IMFSample * sample, bool force_kf)
	{
		if (!VideoMft || sample == nullptr) return(false);

		if (VideoIsAsync) {
			if (VideoPump == nullptr) return(false);
			auto const deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
			for (;;) {
				if (!Drain_Video_Async_Pending()) {
					return(false);
				}
				bool can_feed = false;
				{
					std::unique_lock<std::mutex> lock(VideoPump->Lock);
					if (VideoPump->Failed) return(false);
					if (VideoPump->NeedInputCount > 0) {
						VideoPump->NeedInputCount--;
						can_feed = true;
					} else if (VideoPump->HaveOutputCount == 0) {
						if (!VideoPump->Cv.wait_until(lock, deadline, [&] {
							return(VideoPump->NeedInputCount > 0 || VideoPump->HaveOutputCount > 0 || VideoPump->Failed || VideoPump->Stopping);
						})) {
							return(false);
						}
					}
				}
				if (can_feed) {
					break;
				}
			}
			if (force_kf) {
				Force_H264_Keyframe(VideoMft.Get());
			}
			HRESULT const hr = VideoMft->ProcessInput(0, sample, 0);
			if (FAILED(hr)) {
				return(false);
			}
			return(Drain_Video_Async_Pending());
		}

		// Synchronous MFT path.
		if (force_kf) {
			Force_H264_Keyframe(VideoMft.Get());
		}
		HRESULT hr = VideoMft->ProcessInput(0, sample, 0);
		if (hr == MF_E_NOTACCEPTING) {
			if (!Drain_Video_Sync()) return(false);
			hr = VideoMft->ProcessInput(0, sample, 0);
		}
		if (FAILED(hr)) {
			return(false);
		}
		return(Drain_Video_Sync());
	}

	bool Drain_Audio_Sync(void)
	{
		if (!AudioMft || !HasAudio) return(true);
		for (int iter = 0; iter < 16; ++iter) {
			MFT_OUTPUT_STREAM_INFO osi = {};
			if (FAILED(AudioMft->GetOutputStreamInfo(0, &osi))) {
				return(false);
			}
			ComPtr<IMFSample> out_sample;
			if (!Allocate_Output_Sample(osi, &out_sample)) {
				return(false);
			}
			MFT_OUTPUT_DATA_BUFFER odb = {};
			odb.dwStreamID = 0;
			odb.pSample = out_sample.Get();
			DWORD status = 0;
			HRESULT const hr = AudioMft->ProcessOutput(0, 1, &odb, &status);
			if (odb.pEvents != nullptr) {
				odb.pEvents->Release();
				odb.pEvents = nullptr;
			}
			if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) {
				break;
			}
			if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
				ComPtr<IMFMediaType> avail;
				if (SUCCEEDED(AudioMft->GetOutputAvailableType(0, 0, &avail)) && avail) {
					AudioMft->SetOutputType(0, avail.Get(), 0);
					ComPtr<IMFMediaType> cur;
					if (SUCCEEDED(AudioMft->GetOutputCurrentType(0, &cur)) && cur) {
						std::lock_guard<std::mutex> lock(RingLock);
						Extract_Blob(cur.Get(), MF_MT_USER_DATA, AudioFmt.UserData);
					}
				}
				continue;
			}
			if (FAILED(hr)) {
				return(false);
			}

			IMFSample * produced = odb.pSample;
			if (produced != nullptr) {
				ComPtr<IMFMediaBuffer> buf;
				if (SUCCEEDED(produced->ConvertToContiguousBuffer(&buf)) && buf) {
					BYTE * src = nullptr;
					DWORD len = 0;
					if (SUCCEEDED(buf->Lock(&src, nullptr, &len)) && src != nullptr && len > 0) {
						EncodedAudioPacket apkt;
						apkt.Data.assign(src, src + len);
						buf->Unlock();

						std::int64_t const default_dur = (1024ll * ClipPacing::HNS_PER_SECOND) / std::max(1, AudioFmt.SampleRate);
						LONGLONG pts = 0;
						LONGLONG dur = 0;
						if (SUCCEEDED(produced->GetSampleTime(&pts))) {
							apkt.PtsHns = pts;
							NextAudioOutPtsHns = pts + default_dur;
						} else {
							apkt.PtsHns = NextAudioOutPtsHns;
							NextAudioOutPtsHns += default_dur;
						}
						if (SUCCEEDED(produced->GetSampleDuration(&dur)) && dur > 0) {
							apkt.DurHns = dur;
						} else {
							apkt.DurHns = default_dur;
						}
						std::lock_guard<std::mutex> lock(RingLock);
						Ring.Push_Audio(std::move(apkt));
					} else if (src != nullptr) {
						buf->Unlock();
					}
				}
				if (!out_sample) {
					produced->Release();
				}
			}
		}
		return(true);
	}
};


LiveRingEncoder::LiveRingEncoder(void) : Data(std::make_unique<Impl>()) {}


LiveRingEncoder::~LiveRingEncoder(void)
{
	Close();
}


bool LiveRingEncoder::Open(RingEncoderConfig const & config, std::string * out_error)
{
	Close();
	Data->Config = config;
	Data->VideoFmt = {};
	Data->VideoFmt.Width = config.Width;
	Data->VideoFmt.Height = config.Height;
	Data->VideoFmt.Fps = config.Fps;
	Data->VideoFmt.VideoBitrate = config.VideoBitrate;
	Data->AudioFmt = {};
	Data->AudioFmt.Present = false;
	Data->AudioFmt.SampleRate = config.AudioSampleRate;
	Data->AudioFmt.Channels = config.AudioChannels;
	Data->AudioFmt.Bitrate = config.AudioBitrate;
	Data->VideoFramesFed = 0;
	Data->NextVideoOutPtsHns = 0;
	Data->NextAudioOutPtsHns = 0;

	auto fail = [&](std::string const & msg) -> bool {
		if (out_error != nullptr) {
			*out_error = msg;
		}
		Close();
		return(false);
	};

	if (config.Width < 64 || config.Height < 64 || (config.Width & 1) != 0 || (config.Height & 1) != 0) {
		return(fail("Replay buffer dimensions must be even and at least 64x64."));
	}
	if (config.Fps <= 0 || config.Fps > 120) {
		return(fail("Replay buffer frame rate is invalid."));
	}

	HRESULT const com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	if (SUCCEEDED(com_hr)) {
		Data->ComOwned = true;
	} else if (com_hr != RPC_E_CHANGED_MODE) {
		return(fail(Format_Hr("COM initialization failed", com_hr)));
	}

	HRESULT const mf_hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
	if (FAILED(mf_hr)) {
		return(fail("Windows Media Foundation is unavailable (install Media Feature Pack on Windows N)."));
	}
	Data->MfStarted = true;

	{
		std::lock_guard<std::mutex> lock(Data->RingLock);
		Data->Ring.Configure(std::max(1, config.WindowSeconds), config.MaxRamBytes);
		Data->Ring.Clear();
	}

	std::string err;
	bool opened_video = false;
	if (config.PreferHardware && ClipEncoder_Probe_Hardware_H264()) {
		opened_video = Data->Try_Open_Video_Mft(true, err);
	}
	if (!opened_video) {
		std::string sw_err;
		opened_video = Data->Try_Open_Video_Mft(false, sw_err);
		if (!opened_video) {
			err = sw_err.empty() ? err : sw_err;
		}
	}
	if (!opened_video) {
		return(fail(err.empty() ? "Could not open H.264 encoder for replay buffer." : err));
	}

	if (config.IncludeAudio) {
		std::string aerr;
		if (!Data->Try_Open_Audio_Mft(aerr)) {
			// Fall back cleanly to video-only if AAC MFT is unavailable rather than failing the buffer.
			Data->AudioFmt.Present = false;
			Data->HasAudio = false;
		}
	}

	Data->Open = true;
	return(true);
}


void LiveRingEncoder::Close(void)
{
	if (Data) {
		Data->Shutdown_All();
	}
}


bool LiveRingEncoder::Is_Open(void) const
{
	return(Data && Data->Open);
}


bool LiveRingEncoder::Used_Hardware_Encoder(void) const
{
	return(Data && Data->UsedHardware);
}


void LiveRingEncoder::Set_Window_Seconds(int seconds)
{
	if (!Data) return;
	Data->Config.WindowSeconds = std::max(1, seconds);
	std::lock_guard<std::mutex> lock(Data->RingLock);
	Data->Ring.Set_Window_Seconds(std::max(1, seconds));
}


bool LiveRingEncoder::Encode_Video_Nv12(std::uint8_t const * nv12_data, std::size_t nv12_bytes, std::int64_t pts_hns, std::int64_t duration_hns)
{
	if (!Data || !Data->Open || !Data->VideoMft || nv12_data == nullptr) {
		return(false);
	}
	std::size_t const expected = static_cast<std::size_t>(Data->Config.Width) * static_cast<std::size_t>(Data->Config.Height) * 3u / 2u;
	if (nv12_bytes < expected) {
		return(false);
	}
	std::int64_t const dur = duration_hns > 0 ? duration_hns : (ClipPacing::HNS_PER_SECOND / std::max(1, Data->Config.Fps));
	ComPtr<IMFSample> sample;
	if (!Build_Sample_From_Bytes(nv12_data, expected, pts_hns, dur, false, &sample)) {
		return(false);
	}

	bool const force_kf = (Data->VideoFramesFed > 0 && (Data->VideoFramesFed % static_cast<std::uint64_t>(std::max(1, Data->Config.Fps))) == 0);
	if (!Data->Encode_Video_Sample(sample.Get(), force_kf)) {
		// If a hardware MFT fails on initial CPU-memory NV12 frames, seamlessly fall back to the software MFT.
		if (Data->UsedHardware && Data->VideoFramesFed < 4) {
			std::string sw_err;
			if (Data->Try_Open_Video_Mft(false, sw_err)) {
				{
					std::lock_guard<std::mutex> lock(Data->RingLock);
					Data->Ring.Clear();
					Data->VideoFmt.SequenceHeader.clear();
				}
				Data->VideoFramesFed = 0;
				Data->NextVideoOutPtsHns = pts_hns;
				if (Data->Encode_Video_Sample(sample.Get(), false)) {
					Data->VideoFramesFed++;
					return(true);
				}
			}
		}
		return(false);
	}
	Data->VideoFramesFed++;
	return(true);
}


bool LiveRingEncoder::Encode_Audio_Pcm_S16(std::int16_t const * pcm_data, std::size_t frame_count, std::int64_t pts_hns)
{
	if (!Data || !Data->Open || !Data->HasAudio || !Data->AudioMft || pcm_data == nullptr || frame_count == 0) {
		return(false);
	}
	std::size_t const bytes = frame_count * static_cast<std::size_t>(Data->AudioFmt.Channels) * sizeof(std::int16_t);
	std::int64_t const dur = (static_cast<std::int64_t>(frame_count) * ClipPacing::HNS_PER_SECOND) / std::max(1, Data->AudioFmt.SampleRate);
	ComPtr<IMFSample> sample;
	if (!Build_Sample_From_Bytes(reinterpret_cast<std::uint8_t const *>(pcm_data), bytes, pts_hns, dur, false, &sample)) {
		return(false);
	}
	HRESULT hr = Data->AudioMft->ProcessInput(0, sample.Get(), 0);
	if (hr == MF_E_NOTACCEPTING) {
		if (!Data->Drain_Audio_Sync()) return(false);
		hr = Data->AudioMft->ProcessInput(0, sample.Get(), 0);
	}
	if (FAILED(hr)) {
		return(false);
	}
	return(Data->Drain_Audio_Sync());
}


bool LiveRingEncoder::Flush(void)
{
	if (!Data || !Data->Open) return(false);
	if (Data->VideoMft) {
		Data->VideoMft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
		Data->VideoMft->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0);
		if (Data->VideoIsAsync && Data->VideoPump != nullptr) {
			auto const deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
			for (;;) {
				if (!Data->Drain_Video_Async_Pending()) break;
				std::unique_lock<std::mutex> lock(Data->VideoPump->Lock);
				if (Data->VideoPump->DrainComplete || Data->VideoPump->Failed || Data->VideoPump->Stopping) {
					break;
				}
				if (Data->VideoPump->HaveOutputCount == 0) {
					if (!Data->VideoPump->Cv.wait_until(lock, deadline, [&] {
						return(Data->VideoPump->HaveOutputCount > 0 || Data->VideoPump->DrainComplete || Data->VideoPump->Failed || Data->VideoPump->Stopping);
					})) {
						break;
					}
				}
			}
			Data->Drain_Video_Async_Pending();
		} else {
			Data->Drain_Video_Sync();
		}
	}
	if (Data->AudioMft && Data->HasAudio) {
		Data->AudioMft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
		Data->AudioMft->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0);
		Data->Drain_Audio_Sync();
	}
	return(true);
}


bool LiveRingEncoder::Snapshot(int window_sec, RingSnapshot & out_snapshot) const
{
	out_snapshot = {};
	if (!Data || !Data->Open) {
		return(false);
	}
	std::lock_guard<std::mutex> lock(Data->RingLock);
	if (!Data->Ring.Snapshot(window_sec, out_snapshot.Video, out_snapshot.Audio)) {
		return(false);
	}
	out_snapshot.VideoFormat = Data->VideoFmt;
	out_snapshot.AudioFormat = Data->AudioFmt;
	if (out_snapshot.Audio.empty()) {
		out_snapshot.AudioFormat.Present = false;
	}
	return(true);
}


std::size_t LiveRingEncoder::Ring_Memory_Bytes(void) const
{
	if (!Data) return(0);
	std::lock_guard<std::mutex> lock(Data->RingLock);
	return(Data->Ring.Memory_Bytes());
}


std::size_t LiveRingEncoder::Ring_Video_Count(void) const
{
	if (!Data) return(0);
	std::lock_guard<std::mutex> lock(Data->RingLock);
	return(Data->Ring.Video_Count());
}


bool Remux_Snapshot_To_Mp4(RingSnapshot const & snapshot, RingRemuxConfig const & config, std::string * out_error, bool * out_low_disk)
{
	if (out_low_disk != nullptr) {
		*out_low_disk = false;
	}
	auto fail = [&](std::string const & msg) -> bool {
		if (out_error != nullptr) {
			*out_error = msg;
		}
		return(false);
	};

	if (config.OutputPath.empty()) {
		return(fail("Instant replay output path is empty."));
	}
	if (snapshot.Video.empty() || !snapshot.Video[0].IsKeyframe) {
		return(fail("No keyframe-aligned video is buffered yet."));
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
		if (out_low_disk != nullptr) {
			*out_low_disk = true;
		}
		return(fail("Not enough free disk space to save instant replay."));
	}

	HRESULT const com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	bool const com_owned = SUCCEEDED(com_hr);
	if (FAILED(com_hr) && com_hr != RPC_E_CHANGED_MODE) {
		return(fail(Format_Hr("COM initialization failed", com_hr)));
	}
	HRESULT const mf_hr = MFStartup(MF_VERSION, MFSTARTUP_LITE);
	if (FAILED(mf_hr)) {
		if (com_owned) CoUninitialize();
		return(fail("Windows Media Foundation is unavailable (install Media Feature Pack on Windows N)."));
	}

	std::string const part_path = ClipPacing::Part_Path_For(config.OutputPath);
	std::string const part_base = std::filesystem::path(part_path).filename().string();
	std::wstring const part_w = To_Wide_Path(part_path);
	std::wstring const final_w = To_Wide_Path(config.OutputPath);
	if (!config.ClipsDir.empty()) {
		ClipEncoder_Track_Active_Part(config.ClipsDir.c_str(), part_base.c_str(), true);
	}

	bool ok = false;
	std::string err;
	{
		ComPtr<IMFByteStream> byte_stream;
		ComPtr<IMFAttributes> attrs;
		ComPtr<IMFSinkWriter> writer;
		HRESULT hr = MFCreateFile(MF_ACCESSMODE_READWRITE, MF_OPENMODE_DELETE_IF_EXIST, MF_FILEFLAGS_NONE, part_w.c_str(), &byte_stream);
		if (FAILED(hr)) {
			err = Format_Hr("MFCreateFile(remux .mp4.part)", hr);
		} else if (FAILED(hr = MFCreateAttributes(&attrs, 4))) {
			err = Format_Hr("MFCreateAttributes(remux)", hr);
		} else {
			attrs->SetGUID(MF_TRANSCODE_CONTAINERTYPE, MFTranscodeContainerType_MPEG4);
			attrs->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, FALSE);
#ifdef MF_MPEG4SINK_MOOV_BEFORE_MDAT
			attrs->SetUINT32(MF_MPEG4SINK_MOOV_BEFORE_MDAT, TRUE);
#endif
			hr = MFCreateSinkWriterFromURL(L"clip.mp4", byte_stream.Get(), attrs.Get(), &writer);
			if (FAILED(hr)) {
				err = Format_Hr("MFCreateSinkWriterFromURL(remux)", hr);
			}
		}

		DWORD vstream = 0;
		DWORD astream = 0;
		bool has_audio = false;
		if (writer) {
			ComPtr<IMFMediaType> h264_type;
			if (!Build_H264_Media_Type(snapshot.VideoFormat, &h264_type)) {
				err = "Failed to build H.264 pass-through type.";
			} else if (FAILED(hr = writer->AddStream(h264_type.Get(), &vstream))) {
				err = Format_Hr("IMFSinkWriter::AddStream(H.264 pass-through)", hr);
			} else if (FAILED(hr = writer->SetInputMediaType(vstream, h264_type.Get(), nullptr))) {
				err = Format_Hr("IMFSinkWriter::SetInputMediaType(H.264 pass-through)", hr);
			} else {
				ok = true;
			}
		}

		if (ok && snapshot.AudioFormat.Present && !snapshot.Audio.empty()) {
			ComPtr<IMFMediaType> aac_type;
			if (!Build_Aac_Media_Type(snapshot.AudioFormat, &aac_type)) {
				err = "Failed to build AAC pass-through type.";
				ok = false;
			} else if (FAILED(hr = writer->AddStream(aac_type.Get(), &astream))) {
				err = Format_Hr("IMFSinkWriter::AddStream(AAC pass-through)", hr);
				ok = false;
			} else if (FAILED(hr = writer->SetInputMediaType(astream, aac_type.Get(), nullptr))) {
				err = Format_Hr("IMFSinkWriter::SetInputMediaType(AAC pass-through)", hr);
				ok = false;
			} else {
				has_audio = true;
			}
		}

		if (ok) {
			hr = writer->BeginWriting();
			if (FAILED(hr)) {
				err = Format_Hr("IMFSinkWriter::BeginWriting(remux)", hr);
				ok = false;
			}
		}

		// Write compressed video and audio packets interleaved by PTS (zero re-encoding).
		std::size_t vi = 0;
		std::size_t ai = 0;
		while (ok && (vi < snapshot.Video.size() || (has_audio && ai < snapshot.Audio.size()))) {
			bool const pick_video = !has_audio || ai >= snapshot.Audio.size()
				|| (vi < snapshot.Video.size() && snapshot.Video[vi].PtsHns <= snapshot.Audio[ai].PtsHns);
			if (pick_video) {
				EncodedVideoPacket const & vp = snapshot.Video[vi++];
				ComPtr<IMFSample> sample;
				if (!Build_Sample_From_Bytes(vp.Data.data(), vp.Data.size(), vp.PtsHns, vp.DurHns, vp.IsKeyframe, &sample)) {
					err = "Failed to allocate H.264 remux sample.";
					ok = false;
					break;
				}
				hr = writer->WriteSample(vstream, sample.Get());
				if (FAILED(hr)) {
					err = Format_Hr("IMFSinkWriter::WriteSample(H.264 remux)", hr);
					ok = false;
					break;
				}
			} else {
				EncodedAudioPacket const & ap = snapshot.Audio[ai++];
				ComPtr<IMFSample> sample;
				if (!Build_Sample_From_Bytes(ap.Data.data(), ap.Data.size(), ap.PtsHns, ap.DurHns, true, &sample)) {
					err = "Failed to allocate AAC remux sample.";
					ok = false;
					break;
				}
				hr = writer->WriteSample(astream, sample.Get());
				if (FAILED(hr)) {
					err = Format_Hr("IMFSinkWriter::WriteSample(AAC remux)", hr);
					ok = false;
					break;
				}
			}
		}

		if (ok) {
			hr = writer->Finalize();
			if (FAILED(hr)) {
				err = Format_Hr("IMFSinkWriter::Finalize(remux)", hr);
				ok = false;
			}
		}
	}

	MFShutdown();
	if (com_owned) {
		CoUninitialize();
	}

	if (ok) {
		if (!ClipEncoder_Ensure_Faststart_File(part_path.c_str())) {
			err = "Failed to verify or apply MP4 faststart layout on instant replay.";
			ok = false;
		} else if (MoveFileExW(part_w.c_str(), final_w.c_str(), MOVEFILE_REPLACE_EXISTING) == FALSE) {
			err = "Failed to rename finalized instant replay clip.";
			ok = false;
		}
	}

	if (!ok) {
		DeleteFileW(part_w.c_str());
	}
	if (!config.ClipsDir.empty()) {
		ClipEncoder_Track_Active_Part(config.ClipsDir.c_str(), part_base.c_str(), false);
	}
	if (!ok && out_error != nullptr) {
		*out_error = err;
	}
	return(ok);
}

}	// namespace ClipRing
