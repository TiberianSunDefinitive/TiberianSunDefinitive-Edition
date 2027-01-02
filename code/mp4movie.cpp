/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "mp4movie.h"

#include "audiodsp.h"
#include "audioengine.h"
#include "cutscenepath.h"
#include "dsaudio.h"
#include "dsurface.h"
#include "gamedirs.h"
#include "shellvideo.h"
#include "vqoption.h"
#include "win.h"

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfreadwrite.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <deque>
#include <vector>

namespace {

template<class T> class ComPtr
{
	public:
		ComPtr(void) : Ptr(nullptr) {}
		~ComPtr(void) {Reset();}
		ComPtr(ComPtr const &) = delete;
		ComPtr & operator = (ComPtr const &) = delete;
		void Reset(void) {if (Ptr != nullptr) {Ptr->Release(); Ptr = nullptr;}}
		T ** operator & (void) {Reset(); return(&Ptr);}
		T * operator -> (void) const {return(Ptr);}
		T * Get(void) const {return(Ptr);}
		operator bool (void) const {return(Ptr != nullptr);}

	private:
		T * Ptr;
};

using MovieClock = std::chrono::steady_clock;

GUID const NoTimeFormat = {0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}};

std::wstring To_Wide(std::string const & text)
{
	if (text.empty()) {
		return(std::wstring());
	}
	int length = MultiByteToWideChar(CP_ACP, 0, text.c_str(), -1, nullptr, 0);
	if (length <= 1) {
		return(std::wstring());
	}
	std::wstring wide((size_t)length, L'\0');
	MultiByteToWideChar(CP_ACP, 0, text.c_str(), -1, &wide[0], length);
	wide.resize((size_t)length - 1);
	return(wide);
}

bool File_Exists_Wide(std::wstring const & path)
{
	if (path.empty()) {
		return(false);
	}
	DWORD attr = GetFileAttributesW(path.c_str());
	return(attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY));
}

std::string Movie_Stem(char const * name)
{
	if (name == nullptr || name[0] == '\0') {
		return(std::string());
	}
	char const * slash = std::max(strrchr(name, '\\'), strrchr(name, '/'));
	char const * start = (slash != nullptr) ? slash + 1 : name;
	char const * dot = strrchr(start, '.');
	if (dot != nullptr && dot > start) {
		return(std::string(start, (size_t)(dot - start)));
	}
	return(std::string(start));
}

std::string Exe_Folder(void)
{
	char path[MAX_PATH];
	DWORD length = GetModuleFileNameA(NULL, path, MAX_PATH);
	while (length > 0 && path[length - 1] != '\\' && path[length - 1] != '/') {
		length--;
	}
	return(std::string(path, length));
}

struct DecodedVideoFrame
{
	LONGLONG PtsMs = 0;
	int Width = 0;
	int Height = 0;
	std::vector<uint32_t> Pixels;
	Mp4MoviePlayer::Nv12Frame Nv12;
};

}	// namespace


std::wstring Mp4Movie_Find_Path(char const * name)
{
	std::string const stem = Movie_Stem(name);
	if (stem.empty()) {
		return(std::wstring());
	}

	std::string const rel = "cutscenes\\Rerender\\" + stem + ".mp4";
	std::string candidates[3] = {
		Exe_Folder() + rel,
		std::string(),
		rel
	};
	std::string data_dir = Data_Directory_Name();
	if (!data_dir.empty()) {
		if (data_dir.back() != '\\' && data_dir.back() != '/') {
			data_dir += '\\';
		}
		candidates[1] = data_dir + rel;
	}

	for (std::string const & cand : candidates) {
		if (cand.empty()) {
			continue;
		}
		std::wstring wide = To_Wide(cand);
		if (File_Exists_Wide(wide)) {
			return(wide);
		}
	}

	std::string const ext_dir = CutscenePath::Active_External_Dir();
	if (!ext_dir.empty()) {
		for (std::string const & cand : CutscenePath::External_Mp4_Candidates(ext_dir, stem)) {
			std::wstring wide = To_Wide(cand);
			if (File_Exists_Wide(wide)) {
				return(wide);
			}
		}
	}
	return(std::wstring());
}


bool Mp4Movie_Available(char const * name)
{
	return(!Mp4Movie_Find_Path(name).empty());
}


struct Mp4MoviePlayer::Impl
{
	bool ComInitialized = false;
	bool MfStarted = false;
	ComPtr<IMFSourceReader> Reader;

	bool UseNv12 = false;
	LONGLONG FirstPicture100ns = 0;
	ShellVideoFormatType Format;
	std::vector<uint8_t> SparePlanes;
	int SrcWidth = 0;
	int SrcHeight = 0;
	LONG SrcStride = 0;
	int Fps = 24;
	int FrameDurationMs = 42;
	int TotalFramesCount = 0;
	int CurFrameIndex = 0;
	LONGLONG DurationMs = 0;
	LONGLONG LastPresentedPtsMs = 0;
	bool AnyPresented = false;

	bool VideoEOF = false;
	bool AudioEOF = true;
	bool HasAudioStream = false;
	std::deque<DecodedVideoFrame> VideoQueue;

	// Streaming AudioEngine state
	int Volume = 255;
	bool AllowAudio = true;
	AudioEngine::PcmStream * AudioStream = nullptr;
	DWORD AudioSampleRate = 0;
	WORD AudioChannels = 0;
	WORD AudioBits = 16;
	WORD AudioBlockAlign = 0;
	DWORD AudioAvgBytesPerSec = 0;
	DWORD AudioRingBytes = 0;
	uint64_t AudioBytesPlayed = 0;
	uint64_t AudioBytesTotal = 0;
	bool AudioStarted = false;
	std::vector<uint8_t> AudioPCM;
	size_t AudioPCMReadPos = 0;

	// Clock & pause tracking
	bool PlaybackStarted = false;
	bool Paused = false;
	MovieClock::time_point ClockOrigin;
	MovieClock::time_point PauseOrigin;
	LONGLONG PausedAccumMs = 0;

	// Target drawing surface state (16-bit pixels)
	int DrawBufferWidth = 0;
	int DrawBufferHeight = 0;
	int DrawX = 0;
	int DrawY = 0;
	int PrimaryColorMode = -1;
	std::vector<int> ScaleMapX;
	std::vector<int> ScaleMapY;
	int ScaleSrcW = 0;
	int ScaleSrcH = 0;
	int ScaleOutW = 0;
	int ScaleOutH = 0;

	~Impl(void)
	{
		Cleanup();
	}

	static float Linear_Gain(int vol)
	{
		int const ds = Convert_HMI_To_Direct_Sound_Volume(std::clamp(vol, 0, 255));
		if (ds <= -10000) return(0.0f);
		return(std::clamp(AudioDsp::Db_To_Gain(static_cast<float>(ds) / 100.0f), 0.0f, 1.0f));
	}

	void Release_Audio(void)
	{
		if (AudioStream != nullptr) {
			AudioEngine::Destroy_Stream(AudioStream);
			AudioStream = nullptr;
		}
		AudioStarted = false;
	}

	void Cleanup(void)
	{
		Release_Audio();
		VideoQueue.clear();
		SparePlanes = {};
		AudioPCM.clear();
		AudioPCMReadPos = 0;
		Reader.Reset();
		if (MfStarted) {
			MFShutdown();
			MfStarted = false;
		}
		if (ComInitialized) {
			CoUninitialize();
			ComInitialized = false;
		}
	}

	void Read_Video_Type(void)
	{
		ComPtr<IMFMediaType> type;
		if (SUCCEEDED(Reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, &type))) {
			Format.Read(Reader.Get(), type.Get());
			SrcWidth = UseNv12 ? (Format.Width & ~1) : Format.SourceWidth;
			SrcHeight = UseNv12 ? (Format.Height & ~1) : Format.SourceHeight;
			SrcStride = Format.Stride;
			UINT32 num = 0;
			UINT32 den = 0;
			if (SUCCEEDED(MFGetAttributeRatio(type.Get(), MF_MT_FRAME_RATE, &num, &den)) && num > 0 && den > 0) {
				Fps = std::max(1, (int)((double)num / (double)den + 0.5));
				FrameDurationMs = std::max(1, (int)(1000.0 * (double)den / (double)num + 0.5));
			}
		}
	}

	bool Init_Audio_Stream(void)
	{
		if (!AllowAudio || Get_Option(OPTION_NO_AUDIO) || !Audio_Available() || !AudioEngine::Is_Available()) {
			return(false);
		}
		if (AudioSampleRate == 0 || AudioChannels == 0 || AudioAvgBytesPerSec == 0) {
			return(false);
		}
		AudioRingBytes = (AudioAvgBytesPerSec * 2);
		AudioRingBytes -= (AudioRingBytes % AudioBlockAlign);
		if (AudioRingBytes < (DWORD)AudioBlockAlign * 64u) {
			return(false);
		}

		AudioStream = AudioEngine::Create_Stream(
			AudioEngine::BUS_MOVIE,
			AudioEngine::PCM_S16,
			std::clamp<int>(AudioChannels, 1, 2),
			static_cast<int>(AudioSampleRate),
			static_cast<int>(AudioRingBytes));
		if (AudioStream == nullptr) {
			return(false);
		}
		AudioEngine::Stream_Set_Volume(AudioStream, Linear_Gain(Volume));
		return(true);
	}

	/// <summary>
	/// Reads the format the decoder gives the sound in and makes the stream that plays it.
	/// The AAC decoder answers 44100 Hz for a track of a lower rate until it has decoded some of
	/// it, and names the true rate with the first samples. A stream made at the first answer plays
	/// a 22050 Hz track twice as fast and an octave too high, so this runs again on that notice.
	/// </summary>
	/// <returns>bool; Can the sound be played?</returns>
	bool Read_Audio_Type(void)
	{
		ComPtr<IMFMediaType> type;
		if (FAILED(Reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, &type))) {
			return(false);
		}
		DWORD const rate = MFGetAttributeUINT32(type.Get(), MF_MT_AUDIO_SAMPLES_PER_SECOND, 0);
		WORD const channels = (WORD)MFGetAttributeUINT32(type.Get(), MF_MT_AUDIO_NUM_CHANNELS, 0);
		WORD const bits = (WORD)MFGetAttributeUINT32(type.Get(), MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
		if (AudioStream != nullptr && rate == AudioSampleRate && channels == AudioChannels && bits == AudioBits) {
			return(true);
		}
		// What is already heard cannot change its rate; the picture then goes on without sound.
		if (AudioStarted || bits != 16) {
			return(false);
		}
		Release_Audio();
		AudioPCM.clear();
		AudioPCMReadPos = 0;
		AudioBytesTotal = 0;
		AudioSampleRate = rate;
		AudioChannels = channels;
		AudioBits = bits;
		AudioBlockAlign = (WORD)(AudioChannels * (AudioBits / 8));
		AudioAvgBytesPerSec = AudioSampleRate * AudioBlockAlign;
		return(Init_Audio_Stream());
	}

	bool Open_File(std::wstring const & path, int volume, bool allow_audio, bool nv12)
	{
		Cleanup();
		UseNv12 = nv12;
		Format = {};
		Volume = std::clamp(volume, 0, 255);
		AllowAudio = allow_audio;

		HRESULT hr_com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		if (hr_com == S_OK || hr_com == S_FALSE) {
			ComInitialized = true;
		} else if (hr_com != RPC_E_CHANGED_MODE) {
			return(false);
		}

		if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
			Cleanup();
			return(false);
		}
		MfStarted = true;

		ComPtr<IMFAttributes> attrs;
		if (FAILED(MFCreateAttributes(&attrs, 2)) || !Shell_Video_Configure_Reader_Attributes(attrs.Get())) {
			Cleanup();
			return(false);
		}
		if (FAILED(MFCreateSourceReaderFromURL(path.c_str(), attrs.Get(), &Reader))) {
			Cleanup();
			return(false);
		}

		Reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
		if (FAILED(Reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE))) {
			Cleanup();
			return(false);
		}
		ComPtr<IMFMediaType> vtype;
		if (FAILED(MFCreateMediaType(&vtype))) {
			Cleanup();
			return(false);
		}
		vtype->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
		vtype->SetGUID(MF_MT_SUBTYPE, UseNv12 ? MFVideoFormat_NV12 : MFVideoFormat_RGB32);
		if (FAILED(Reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, vtype.Get()))) {
			Cleanup();
			return(false);
		}
		Read_Video_Type();
		if (SrcWidth <= 0 || SrcHeight <= 0) {
			Cleanup();
			return(false);
		}

		PROPVARIANT val;
		PropVariantInit(&val);
		DurationMs = 0;
		if (SUCCEEDED(Reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &val)) && val.vt == VT_UI8) {
			DurationMs = (LONGLONG)(val.uhVal.QuadPart / 10000ULL);
		}
		PropVariantClear(&val);
		TotalFramesCount = (DurationMs > 0) ? std::max(1, (int)((DurationMs * (LONGLONG)Fps + 500LL) / 1000LL)) : 1;

		// Optional audio stream
		VideoEOF = false;
		AudioEOF = true;
		HasAudioStream = false;
		if (AllowAudio && !Get_Option(OPTION_NO_AUDIO) && Audio_Available() && AudioEngine::Is_Available()) {
			if (SUCCEEDED(Reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, TRUE))) {
				ComPtr<IMFMediaType> atype;
				if (SUCCEEDED(MFCreateMediaType(&atype))) {
					atype->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
					atype->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
					atype->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
					if (SUCCEEDED(Reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_AUDIO_STREAM, nullptr, atype.Get()))) {
						if (Read_Audio_Type()) {
							HasAudioStream = true;
							AudioEOF = false;
						}
					}
				}
				if (!HasAudioStream) {
					Reader->SetStreamSelection(MF_SOURCE_READER_FIRST_AUDIO_STREAM, FALSE);
				}
			}
		}

		CurFrameIndex = 0;
		AnyPresented = false;
		LastPresentedPtsMs = 0;
		PlaybackStarted = false;
		Paused = false;
		PausedAccumMs = 0;
		Reset_Audio_Cursors();
		Pump_Reader(UseNv12 ? 4 : 2, HasAudioStream ? (AudioAvgBytesPerSec / 2) : 0);
		if (UseNv12 && VideoQueue.empty()) {
			Cleanup();
			return(false);
		}
		return(true);
	}

	void Reset_Audio_Cursors(void)
	{
		AudioBytesPlayed = 0;
		AudioBytesTotal = 0;
		AudioStarted = false;
		AudioPCM.clear();
		AudioPCMReadPos = 0;
		if (AudioStream != nullptr) {
			AudioEngine::Stream_Reset(AudioStream);
		}
	}

	bool Decode_Video_Sample(IMFSample * sample, LONGLONG pts_100ns)
	{
		ComPtr<IMFMediaBuffer> buf;
		if (FAILED(sample->ConvertToContiguousBuffer(&buf))) {
			return(false);
		}

		// Media Foundation can include two frames of H.264 lead-in, so the shell clock
		// and dissolve start at the first picture.
		if (UseNv12) {
			if (CurFrameIndex == 0 && VideoQueue.empty()) FirstPicture100ns = pts_100ns;
			pts_100ns -= FirstPicture100ns;
		}
		DecodedVideoFrame vf;
		vf.PtsMs = pts_100ns / 10000LL;
		if (UseNv12) {
			Nv12Frame & picture = vf.Nv12;
			picture.Planes.swap(SparePlanes);
			if (!Format.Copy_Nv12(buf.Get(), picture.Planes)) return(false);
			picture.Width = SrcWidth;
			picture.Height = SrcHeight;
			picture.Bt709 = Format.Bt709;
			picture.FullRange = Format.FullRange;
			picture.Seconds = (double)pts_100ns / 10000000.0;
			VideoQueue.push_back(std::move(vf));
			return(true);
		}

		BYTE * scan0 = nullptr;
		LONG pitch = 0;
		BYTE * data = nullptr;
		bool twod = false;
		ComPtr<IMF2DBuffer> flat;
		if (SUCCEEDED(buf->QueryInterface(IID_PPV_ARGS(&flat))) && SUCCEEDED(flat->Lock2D(&scan0, &pitch))) {
			twod = true;
		} else {
			DWORD max_len = 0;
			DWORD cur_len = 0;
			if (FAILED(buf->Lock(&data, &max_len, &cur_len))) {
				return(false);
			}
			pitch = (SrcStride != 0) ? SrcStride : (SrcWidth * 4);
			scan0 = (pitch < 0) ? (data + (size_t)(SrcHeight - 1) * (size_t)(-pitch)) : data;
		}

		vf.Width = SrcWidth;
		vf.Height = SrcHeight;
		vf.Pixels.resize((size_t)SrcWidth * (size_t)SrcHeight);
		for (int y = 0; y < SrcHeight; ++y) {
			uint32_t const * row = (uint32_t const *)(scan0 + (ptrdiff_t)y * pitch);
			memcpy(vf.Pixels.data() + (size_t)y * (size_t)SrcWidth, row, (size_t)SrcWidth * sizeof(uint32_t));
		}

		if (twod) {
			flat->Unlock2D();
		} else {
			buf->Unlock();
		}
		VideoQueue.push_back(std::move(vf));
		return(true);
	}

	void Decode_Audio_Sample(IMFSample * sample)
	{
		ComPtr<IMFMediaBuffer> buf;
		if (FAILED(sample->ConvertToContiguousBuffer(&buf))) {
			return;
		}
		BYTE * data = nullptr;
		DWORD max_len = 0;
		DWORD cur_len = 0;
		if (SUCCEEDED(buf->Lock(&data, &max_len, &cur_len)) && cur_len > 0) {
			if (AudioPCMReadPos > 65536) {
				AudioPCM.erase(AudioPCM.begin(), AudioPCM.begin() + (ptrdiff_t)AudioPCMReadPos);
				AudioPCMReadPos = 0;
			}
			size_t old_sz = AudioPCM.size();
			AudioPCM.resize(old_sz + cur_len);
			memcpy(AudioPCM.data() + old_sz, data, cur_len);
			AudioBytesTotal += cur_len;
			buf->Unlock();
		} else if (data != nullptr) {
			buf->Unlock();
		}
	}

	void Pump_Reader(size_t target_video_frames, size_t target_audio_bytes)
	{
		for (int steps = 0; !VideoEOF && VideoQueue.size() < target_video_frames && steps < 32; ++steps) {
			DWORD flags = 0;
			LONGLONG ts = 0;
			ComPtr<IMFSample> sample;
			HRESULT hr = Reader->ReadSample((DWORD)MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &ts, &sample);
			if (FAILED(hr) || (flags & MF_SOURCE_READERF_ERROR)) {
				VideoEOF = true;
				break;
			}
			if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
				Read_Video_Type();
			}
			if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
				VideoEOF = true;
				break;
			}
			if (sample && !Decode_Video_Sample(sample.Get(), ts) && UseNv12) {
				VideoEOF = true;
				break;
			}
		}

		for (int steps = 0; HasAudioStream && !AudioEOF && (AudioPCM.size() - AudioPCMReadPos) < target_audio_bytes && steps < 128; ++steps) {
			DWORD flags = 0;
			LONGLONG ts = 0;
			ComPtr<IMFSample> sample;
			HRESULT hr = Reader->ReadSample((DWORD)MF_SOURCE_READER_FIRST_AUDIO_STREAM, 0, nullptr, &flags, &ts, &sample);
			if (FAILED(hr) || (flags & MF_SOURCE_READERF_ERROR)) {
				AudioEOF = true;
				break;
			}
			if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !Read_Audio_Type()) {
				Release_Audio();
				HasAudioStream = false;
				AudioEOF = true;
				break;
			}
			if (flags & MF_SOURCE_READERF_ENDOFSTREAM) {
				AudioEOF = true;
				break;
			}
			if (sample) {
				Decode_Audio_Sample(sample.Get());
			}
		}
	}

	void Feed_Ring_Buffer(DWORD target_ahead)
	{
		if (AudioStream == nullptr) {
			return;
		}
		int const buffered = AudioEngine::Stream_Buffered_Bytes(AudioStream);
		if (buffered < static_cast<int>(target_ahead) && AudioPCMReadPos < AudioPCM.size()) {
			size_t const avail = AudioPCM.size() - AudioPCMReadPos;
			int const room = AudioEngine::Stream_Available_Write_Bytes(AudioStream);
			int const want = std::min<int>(static_cast<int>(avail), room);
			if (want > 0) {
				int const wrote = AudioEngine::Stream_Write(AudioStream, AudioPCM.data() + AudioPCMReadPos, want);
				AudioPCMReadPos += static_cast<size_t>(wrote);
			}
		}
		if (AudioEOF && AudioPCMReadPos >= AudioPCM.size()) {
			AudioEngine::Stream_Mark_Eof(AudioStream);
		}
	}

	void Poll_Audio(void)
	{
		if (!HasAudioStream || AudioStream == nullptr) {
			return;
		}
		if (AudioStarted) {
			AudioBytesPlayed = AudioEngine::Stream_Played_Bytes(AudioStream);
		}
		Feed_Ring_Buffer(AudioRingBytes / 2);
		if (AudioEOF && AudioPCMReadPos >= AudioPCM.size() && AudioEngine::Stream_Is_Finished(AudioStream)) {
			AudioEngine::Stream_Stop(AudioStream);
		}
	}

	bool Audio_Drained(void) const
	{
		if (!HasAudioStream || AudioStream == nullptr || AudioAvgBytesPerSec == 0) {
			return(true);
		}
		return(AudioEOF && AudioPCMReadPos >= AudioPCM.size() && AudioEngine::Stream_Is_Finished(AudioStream));
	}

	LONGLONG Master_Clock_Ms(void) const
	{
		LONGLONG wall_ms = 0;
		if (PlaybackStarted) {
			auto now = Paused ? PauseOrigin : MovieClock::now();
			wall_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - ClockOrigin).count() - PausedAccumMs;
			wall_ms = std::max<LONGLONG>(0, wall_ms);
		}
		if (HasAudioStream && AudioStream != nullptr && AudioStarted && AudioAvgBytesPerSec > 0) {
			LONGLONG audio_ms = (LONGLONG)((AudioBytesPlayed * 1000ULL) / AudioAvgBytesPerSec);
			if (!Audio_Drained()) {
				return(audio_ms);
			}
			return(std::max(audio_ms, wall_ms));
		}
		return(wall_ms);
	}

	bool Blit_To_Surface(DecodedVideoFrame const & vf, LockFn lock_cb, UnlockFn unlock_cb, void * user)
	{
		if (lock_cb == nullptr || unlock_cb == nullptr) {
			return(false);
		}
		void * raw = lock_cb(user);
		if (raw == nullptr) {
			return(false);
		}
		if (DrawBufferWidth <= 0 || DrawBufferHeight <= 0) {
			unlock_cb(user);
			return(false);
		}

		int const avail_w = std::max(1, DrawBufferWidth - DrawX);
		int const avail_h = std::max(1, DrawBufferHeight - DrawY);
		int const out_w = std::min(vf.Width, avail_w);
		int const out_h = std::min(vf.Height, avail_h);

		if (ScaleSrcW != vf.Width || ScaleSrcH != vf.Height || ScaleOutW != out_w || ScaleOutH != out_h) {
			ScaleSrcW = vf.Width;
			ScaleSrcH = vf.Height;
			ScaleOutW = out_w;
			ScaleOutH = out_h;
			ScaleMapX.resize((size_t)out_w);
			ScaleMapY.resize((size_t)out_h);
			for (int x = 0; x < out_w; ++x) {
				ScaleMapX[(size_t)x] = (out_w == vf.Width) ? x : std::clamp((int)((long long)x * vf.Width / out_w), 0, vf.Width - 1);
			}
			for (int y = 0; y < out_h; ++y) {
				ScaleMapY[(size_t)y] = (out_h == vf.Height) ? y : std::clamp((int)((long long)y * vf.Height / out_h), 0, vf.Height - 1);
			}
		}

		int cmode = (PrimaryColorMode >= 0) ? PrimaryColorMode : DSurface::Get_Primary_Color_Mode();
		bool const is565 = (cmode != COLORMODE_555);
		uint16_t * dst_base = (uint16_t *)raw;

		if (out_w == vf.Width && out_h == vf.Height) {
			for (int y = 0; y < out_h; ++y) {
				uint32_t const * src = vf.Pixels.data() + (size_t)y * (size_t)vf.Width;
				uint16_t * dst = dst_base + (size_t)(DrawY + y) * (size_t)DrawBufferWidth + DrawX;
				if (is565) {
					for (int x = 0; x < out_w; ++x) {
						uint32_t p = src[x];
						dst[x] = (uint16_t)((((p >> 19) & 0x1F) << 11) | (((p >> 10) & 0x3F) << 5) | ((p >> 3) & 0x1F));
					}
				} else {
					for (int x = 0; x < out_w; ++x) {
						uint32_t p = src[x];
						dst[x] = (uint16_t)((((p >> 19) & 0x1F) << 10) | (((p >> 11) & 0x1F) << 5) | ((p >> 3) & 0x1F));
					}
				}
			}
		} else {
			for (int y = 0; y < out_h; ++y) {
				uint32_t const * src = vf.Pixels.data() + (size_t)ScaleMapY[(size_t)y] * (size_t)vf.Width;
				uint16_t * dst = dst_base + (size_t)(DrawY + y) * (size_t)DrawBufferWidth + DrawX;
				if (is565) {
					for (int x = 0; x < out_w; ++x) {
						uint32_t p = src[ScaleMapX[(size_t)x]];
						dst[x] = (uint16_t)((((p >> 19) & 0x1F) << 11) | (((p >> 10) & 0x3F) << 5) | ((p >> 3) & 0x1F));
					}
				} else {
					for (int x = 0; x < out_w; ++x) {
						uint32_t p = src[ScaleMapX[(size_t)x]];
						dst[x] = (uint16_t)((((p >> 19) & 0x1F) << 10) | (((p >> 11) & 0x1F) << 5) | ((p >> 3) & 0x1F));
					}
				}
			}
		}

		unlock_cb(user);
		return(true);
	}
};


Mp4MoviePlayer::Mp4MoviePlayer(void) :
	Pimpl(new Impl)
{
}


Mp4MoviePlayer::~Mp4MoviePlayer(void)
{
	delete Pimpl;
	Pimpl = nullptr;
}


bool Mp4MoviePlayer::Open(std::wstring const & path, int volume, bool allow_audio)
{
	return(Pimpl != nullptr && Pimpl->Open_File(path, volume, allow_audio, false));
}


bool Mp4MoviePlayer::Open_Nv12(std::wstring const & path, int volume, bool allow_audio)
{
	return(Pimpl != nullptr && Pimpl->Open_File(path, volume, allow_audio, true));
}


void Mp4MoviePlayer::Close(void)
{
	if (Pimpl != nullptr) {
		Pimpl->Cleanup();
	}
}


bool Mp4MoviePlayer::Reset(void)
{
	return(Seek_To_Frame(0));
}


bool Mp4MoviePlayer::Seek_To_Frame(int frame)
{
	if (Pimpl == nullptr || !Pimpl->Reader) {
		return(false);
	}
	int const target_frame = std::max(0, frame);
	Pimpl->VideoQueue.clear();
	Pimpl->VideoEOF = false;
	Pimpl->AudioEOF = !Pimpl->HasAudioStream;
	Pimpl->CurFrameIndex = target_frame;
	Pimpl->AnyPresented = false;
	Pimpl->LastPresentedPtsMs = (target_frame > 0) ? ((LONGLONG)target_frame * 1000LL / std::max(1, Pimpl->Fps)) : 0;
	Pimpl->PlaybackStarted = false;
	Pimpl->Paused = false;
	Pimpl->PausedAccumMs = 0;
	Pimpl->Reset_Audio_Cursors();

	PROPVARIANT pos;
	PropVariantInit(&pos);
	pos.vt = VT_I8;
	pos.hVal.QuadPart = (target_frame > 0) ? (static_cast<LONGLONG>(target_frame) * 10000000LL / std::max(1, Pimpl->Fps)) : 0LL;
	HRESULT hr = Pimpl->Reader->SetCurrentPosition(NoTimeFormat, pos);
	PropVariantClear(&pos);
	Pimpl->Pump_Reader(Pimpl->UseNv12 ? 4 : 2, Pimpl->HasAudioStream ? (Pimpl->AudioAvgBytesPerSec / 2) : 0);
	return(SUCCEEDED(hr));
}


int Mp4MoviePlayer::Width(void) const
{
	return(Pimpl != nullptr ? Pimpl->SrcWidth : 0);
}


int Mp4MoviePlayer::Height(void) const
{
	return(Pimpl != nullptr ? Pimpl->SrcHeight : 0);
}


int Mp4MoviePlayer::Frame_Rate(void) const
{
	return(Pimpl != nullptr ? Pimpl->Fps : 0);
}


int Mp4MoviePlayer::Total_Frames(void) const
{
	return(Pimpl != nullptr ? Pimpl->TotalFramesCount : 0);
}


int Mp4MoviePlayer::Current_Frame(void) const
{
	return(Pimpl != nullptr ? Pimpl->CurFrameIndex : 0);
}


void Mp4MoviePlayer::Set_Volume(int volume)
{
	if (Pimpl == nullptr) {
		return;
	}
	Pimpl->Volume = std::clamp(volume, 0, 255);
	if (Pimpl->AudioStream != nullptr) {
		AudioEngine::Stream_Set_Volume(Pimpl->AudioStream, Mp4MoviePlayer::Impl::Linear_Gain(Pimpl->Volume));
	}
}


void Mp4MoviePlayer::Set_Draw_Target(int buffer_stride_px, int buffer_height, int x_offset, int y_offset, int primary_color_mode)
{
	if (Pimpl == nullptr) {
		return;
	}
	if (buffer_stride_px > 0) Pimpl->DrawBufferWidth = buffer_stride_px;
	if (buffer_height > 0) Pimpl->DrawBufferHeight = buffer_height;
	if (x_offset >= 0) Pimpl->DrawX = x_offset;
	if (y_offset >= 0) Pimpl->DrawY = y_offset;
	if (primary_color_mode >= 0) Pimpl->PrimaryColorMode = primary_color_mode;
}


void Mp4MoviePlayer::Pause(void)
{
	if (Pimpl == nullptr || Pimpl->Paused) {
		return;
	}
	Pimpl->Paused = true;
	Pimpl->PauseOrigin = MovieClock::now();
	if (Pimpl->AudioStream != nullptr && Pimpl->AudioStarted) {
		Pimpl->AudioBytesPlayed = AudioEngine::Stream_Played_Bytes(Pimpl->AudioStream);
		AudioEngine::Stream_Stop(Pimpl->AudioStream);
	}
}


void Mp4MoviePlayer::Resume(void)
{
	if (Pimpl == nullptr || !Pimpl->Paused) {
		return;
	}
	if (Pimpl->PlaybackStarted) {
		Pimpl->PausedAccumMs += std::chrono::duration_cast<std::chrono::milliseconds>(
			MovieClock::now() - Pimpl->PauseOrigin).count();
	}
	Pimpl->Paused = false;
	if (Pimpl->AudioStream != nullptr && Pimpl->AudioStarted && !Pimpl->Audio_Drained()) {
		AudioEngine::Stream_Set_Volume(Pimpl->AudioStream, Mp4MoviePlayer::Impl::Linear_Gain(Pimpl->Volume));
		AudioEngine::Stream_Start(Pimpl->AudioStream);
	}
}


bool Mp4MoviePlayer::Is_Paused(void) const
{
	return(Pimpl != nullptr && Pimpl->Paused);
}


bool Mp4MoviePlayer::Walk(LockFn lock_cb, UnlockFn unlock_cb, DrawFn draw_cb, void * user, bool & finished)
{
	return(Step(lock_cb, unlock_cb, draw_cb, user, nullptr, finished));
}


bool Mp4MoviePlayer::Walk_Nv12(Nv12Frame & frame, bool & finished)
{
	return(Step(nullptr, nullptr, nullptr, nullptr, &frame, finished));
}


bool Mp4MoviePlayer::Step(LockFn lock_cb, UnlockFn unlock_cb, DrawFn draw_cb, void * user, Nv12Frame * frame, bool & finished)
{
	finished = false;
	if (Pimpl == nullptr || !Pimpl->Reader || Pimpl->Paused || Pimpl->UseNv12 != (frame != nullptr)) {
		return(false);
	}

	if (!Pimpl->PlaybackStarted) {
		Pimpl->PlaybackStarted = true;
		Pimpl->ClockOrigin = MovieClock::now();
		Pimpl->PausedAccumMs = 0;
		Pimpl->Pump_Reader(4, Pimpl->HasAudioStream ? Pimpl->AudioAvgBytesPerSec : 0);
		if (Pimpl->HasAudioStream && Pimpl->AudioStream != nullptr) {
			Pimpl->Feed_Ring_Buffer(Pimpl->AudioRingBytes / 2);
			AudioEngine::Stream_Set_Volume(Pimpl->AudioStream, Mp4MoviePlayer::Impl::Linear_Gain(Pimpl->Volume));
			Pimpl->AudioStarted = AudioEngine::Stream_Start(Pimpl->AudioStream);
		}
	} else {
		Pimpl->Pump_Reader(4, Pimpl->HasAudioStream ? (Pimpl->AudioAvgBytesPerSec / 2) : 0);
		Pimpl->Poll_Audio();
	}

	LONGLONG const now_ms = Pimpl->Master_Clock_Ms();
	bool drew = false;
	DecodedVideoFrame chosen;
	bool have_due = false;

	while (!Pimpl->VideoQueue.empty()) {
		if (!Pimpl->AnyPresented || Pimpl->VideoQueue.front().PtsMs <= now_ms) {
			chosen = std::move(Pimpl->VideoQueue.front());
			Pimpl->VideoQueue.pop_front();
			Pimpl->CurFrameIndex++;
			Pimpl->AnyPresented = true;
			Pimpl->LastPresentedPtsMs = chosen.PtsMs;
			have_due = true;
		} else {
			break;
		}
	}

	if (have_due) {
		if (frame != nullptr) {
			Pimpl->SparePlanes.swap(frame->Planes);
			*frame = std::move(chosen.Nv12);
			drew = true;
		} else if (Pimpl->Blit_To_Surface(chosen, lock_cb, unlock_cb, user)) {
			if (draw_cb != nullptr) {
				draw_cb(user);
			}
			drew = true;
		}
	}

	if (Pimpl->VideoEOF && Pimpl->VideoQueue.empty()) {
		LONGLONG const video_end_ms = std::max(Pimpl->DurationMs, Pimpl->LastPresentedPtsMs + Pimpl->FrameDurationMs);
		if (now_ms >= video_end_ms && (Pimpl->Audio_Drained() || now_ms >= video_end_ms + 250)) {
			finished = true;
		}
	}
	return(drew);
}
