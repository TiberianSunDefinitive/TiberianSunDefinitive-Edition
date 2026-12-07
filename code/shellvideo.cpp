/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shellvideo.h"

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mfobjects.h>
#include <mfreadwrite.h>
#include <propvarutil.h>

#include <chrono>
#include <random>

#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "propsys.lib")


namespace {

// A COM interface released when it goes out of scope.
template<class T> class ComPtr
{
	public:
		ComPtr(void) : Ptr(nullptr) {}
		~ComPtr(void) {Reset();}
		ComPtr(ComPtr const &) = delete;
		ComPtr & operator = (ComPtr const &) = delete;
		void Reset(void) {if (Ptr != nullptr) {Ptr->Release(); Ptr = nullptr;}}
		void Swap(ComPtr & other) {T * tmp = Ptr; Ptr = other.Ptr; other.Ptr = tmp;}
		T ** operator & (void) {Reset(); return(&Ptr);}
		T * operator -> (void) const {return(Ptr);}
		T * Get(void) const {return(Ptr);}
		operator bool (void) const {return(Ptr != nullptr);}

	private:
		T * Ptr;
};


// A position in 100 nanosecond units, the reader's own, is spoken of with a null time format.
GUID const NoTimeFormat = {0, 0, 0, {0, 0, 0, 0, 0, 0, 0, 0}};

int Smaller(int a, int b) {return(a < b ? a : b);}
int Larger(int a, int b) {return(a > b ? a : b);}

}


bool Shell_Video_Configure_Reader_Attributes(IMFAttributes * attributes)
{
	if (attributes == nullptr) {
		return(false);
	}
	if (FAILED(attributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE))) {
		return(false);
	}
	// Decode RGB32 frames on CPU without uncoordinated DXVA/GPU decoder contexts alongside D3D12.
	if (FAILED(attributes->SetUINT32(MF_READWRITE_ENABLE_HARDWARE_TRANSFORMS, FALSE))) {
		return(false);
	}
	return(true);
}


ShellVideoClass::ShellVideoClass(void) :
	Worker(),
	Lock(),
	Wake(),
	Quit(false),
	HasRequest(false),
	Request(),
	NextId(0),
	Latest(),
	LatestNew(false),
	LatestId(0),
	WantedId(0),
	FailedFlag(false),
	StartedFlag(false)
{
}


ShellVideoClass::~ShellVideoClass(void)
{
	Stop();
}


void ShellVideoClass::Stop(void)
{
	{
		std::lock_guard<std::mutex> guard(Lock);
		Quit = true;
		HasRequest = false;
		LatestNew = false;
		WantedId = ++NextId;
	}
	Wake.notify_all();
	if (Worker.joinable()) {
		Worker.join();
	}
	{
		std::lock_guard<std::mutex> guard(Lock);
		Quit = false;
		Latest.clear();
		FailedFlag = false;
		StartedFlag = false;
	}
}


void ShellVideoClass::Play(std::wstring const & path, double startmin, double startmax, double seconds, int width, int height)
{
	{
		std::lock_guard<std::mutex> guard(Lock);
		Quit = false;
		Request.Path = path;
		Request.StartMin = startmin;
		Request.StartMax = startmax;
		Request.Seconds = seconds;
		Request.Width = width;
		Request.Height = height;
		Request.Id = ++NextId;
		WantedId = Request.Id;
		HasRequest = true;
		LatestNew = false;
		FailedFlag = false;
		StartedFlag = false;
	}
	if (!Worker.joinable()) {
		Worker = std::thread(&ShellVideoClass::Run, this);
	}
	Wake.notify_all();
}


bool ShellVideoClass::Fetch(std::vector<uint32_t> & pixels)
{
	std::lock_guard<std::mutex> guard(Lock);
	if (!LatestNew || LatestId != WantedId) {
		return(false);
	}
	pixels = Latest;
	LatestNew = false;
	return(true);
}


/*
**	The decoding thread. It takes the newest request, opens the file, goes to a random place in
**	it and decodes frame after frame, each held back until its time, so the stretch plays at the
**	file's own speed. The sound track is never selected, so nothing is decoded for it.
*/
void ShellVideoClass::Run(void)
{
	bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
	bool started = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));
	std::mt19937 random((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());

	ComPtr<IMFSourceReader> reader;
	RequestType current;
	LONGLONG startposition = 0;
	LONGLONG basetime = 0;
	LONGLONG lastframestamp = 0;
	bool clocked = false;
	std::chrono::steady_clock::time_point clockstart;
	int sourcewidth = 0;
	int sourceheight = 0;
	LONG stride = 0;
	LONGLONG fileduration = 0;
	std::vector<uint32_t> frame;
	std::vector<int> map_x;
	std::vector<int> map_y;
	int map_sw = 0;
	int map_sh = 0;
	int map_dw = 0;
	int map_dh = 0;

	auto read_type = [&](void) {
		ComPtr<IMFMediaType> type;
		if (SUCCEEDED(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, &type))) {
			UINT32 w = 0;
			UINT32 h = 0;
			if (SUCCEEDED(MFGetAttributeSize(type.Get(), MF_MT_FRAME_SIZE, &w, &h))) {
				sourcewidth = (int)w;
				sourceheight = (int)h;
			}
			stride = (LONG)MFGetAttributeUINT32(type.Get(), MF_MT_DEFAULT_STRIDE, 0);
		}
	};

	auto open = [&](RequestType const & request) -> bool {
		reader.Reset();
		clocked = false;
		ComPtr<IMFAttributes> attributes;
		if (FAILED(MFCreateAttributes(&attributes, 2))) return(false);
		if (!Shell_Video_Configure_Reader_Attributes(attributes.Get())) return(false);
		if (FAILED(MFCreateSourceReaderFromURL(request.Path.c_str(), attributes.Get(), &reader))) return(false);

		reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE);
		if (FAILED(reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE))) return(false);
		ComPtr<IMFMediaType> type;
		if (FAILED(MFCreateMediaType(&type))) return(false);
		type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
		type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32);
		if (FAILED(reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, type.Get()))) return(false);
		read_type();
		if (sourcewidth <= 0 || sourceheight <= 0) return(false);

		PROPVARIANT value;
		PropVariantInit(&value);
		fileduration = 0;
		if (SUCCEEDED(reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &value)) && value.vt == VT_UI8) {
			fileduration = (LONGLONG)value.uhVal.QuadPart;
		}
		PropVariantClear(&value);
		startposition = 0;
		return(true);
	};

	// A random place in the file, with the stretch's length left after it where there is room.
	auto pick = [&](RequestType const & request) {
		startposition = 0;
		if (fileduration > 0) {
			double span = std::uniform_real_distribution<double>(0.0, 1.0)(random);
			double fraction = request.StartMin + (request.StartMax - request.StartMin) * span;
			double start = fraction * (double)fileduration;
			double length = request.Seconds * 10000000.0;
			if (start + length > (double)fileduration) start = (double)fileduration - length;
			if (start < 0.0) start = 0.0;
			startposition = (LONGLONG)start;
		}
		PROPVARIANT position;
		InitPropVariantFromInt64(startposition, &position);
		reader->SetCurrentPosition(NoTimeFormat, position);
		PropVariantClear(&position);
		clocked = false;
	};

	// Probes a decoded sample for darkness/flatness on the coarse 32x18 grid without scaling.
	auto is_dull_sample = [&](IMFSample * sample, bool & ok) -> bool {
		ok = false;
		ComPtr<IMFMediaBuffer> buffer;
		if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return(true);

		BYTE * scan0 = nullptr;
		LONG pitch = 0;
		BYTE * data = nullptr;
		bool twod = false;
		ComPtr<IMF2DBuffer> flat;
		if (SUCCEEDED(buffer->QueryInterface(IID_PPV_ARGS(&flat))) && SUCCEEDED(flat->Lock2D(&scan0, &pitch))) {
			twod = true;
		} else {
			DWORD maximum = 0;
			DWORD length = 0;
			if (FAILED(buffer->Lock(&data, &maximum, &length))) return(true);
			pitch = stride != 0 ? stride : sourcewidth * 4;
			scan0 = pitch < 0 ? data + (size_t)(sourceheight - 1) * (size_t)(-pitch) : data;
		}

		unsigned long long sum = 0;
		unsigned long long square = 0;
		int count = 0;
		for (int gy = 0; gy < 18; gy++) {
			int y = (int)((long long)(gy * 2 + 1) * sourceheight / 36);
			uint32_t const * row = (uint32_t const *)(scan0 + (ptrdiff_t)y * pitch);
			for (int gx = 0; gx < 32; gx++) {
				int x = (int)((long long)(gx * 2 + 1) * sourcewidth / 64);
				uint32_t pixel = row[x];
				unsigned luma = (((pixel >> 16) & 0xFF) * 54 + ((pixel >> 8) & 0xFF) * 183 + (pixel & 0xFF) * 19) >> 8;
				sum += luma;
				square += (unsigned long long)luma * luma;
				count++;
			}
		}

		if (twod) flat->Unlock2D(); else buffer->Unlock();
		ok = true;
		double mean = (double)sum / count;
		double variance = (double)square / count - mean * mean;
		return(mean < 14.0 || variance < 36.0);
	};

	// Takes a frame as the reader gives it and fits it to the size asked for.
	auto convert = [&](IMFSample * sample, RequestType const & request) {
		ComPtr<IMFMediaBuffer> buffer;
		if (FAILED(sample->ConvertToContiguousBuffer(&buffer))) return(false);

		BYTE * scan0 = nullptr;
		LONG pitch = 0;
		BYTE * data = nullptr;
		bool twod = false;
		ComPtr<IMF2DBuffer> flat;
		if (SUCCEEDED(buffer->QueryInterface(IID_PPV_ARGS(&flat))) && SUCCEEDED(flat->Lock2D(&scan0, &pitch))) {
			twod = true;
		} else {
			DWORD maximum = 0;
			DWORD length = 0;
			if (FAILED(buffer->Lock(&data, &maximum, &length))) return(false);
			pitch = stride != 0 ? stride : sourcewidth * 4;

			// Rows run bottom up when the stride is negative: the first row in memory is the last.
			scan0 = pitch < 0 ? data + (size_t)(sourceheight - 1) * (size_t)(-pitch) : data;
		}

		int outwidth = request.Width;
		int outheight = request.Height;
		if (map_sw != sourcewidth || map_sh != sourceheight || map_dw != outwidth || map_dh != outheight) {
			map_sw = sourcewidth;
			map_sh = sourceheight;
			map_dw = outwidth;
			map_dh = outheight;
			int cropwidth = sourcewidth;
			int cropheight = sourceheight;
			if ((long long)sourcewidth * outheight > (long long)sourceheight * outwidth) {
				cropwidth = Larger(1, (int)((long long)sourceheight * outwidth / outheight));
			} else {
				cropheight = Larger(1, (int)((long long)sourcewidth * outheight / outwidth));
			}
			int cropx = (sourcewidth - cropwidth) / 2;
			int cropy = (sourceheight - cropheight) / 2;
			map_x.resize((size_t)outwidth);
			map_y.resize((size_t)outheight);
			for (int x = 0; x < outwidth; x++) {
				int sx = cropx + (int)((long long)x * cropwidth / outwidth);
				map_x[(size_t)x] = Smaller(Larger(sx, 0), sourcewidth - 1);
			}
			for (int y = 0; y < outheight; y++) {
				int sy = cropy + (int)((long long)y * cropheight / outheight);
				map_y[(size_t)y] = Smaller(Larger(sy, 0), sourceheight - 1);
			}
		}

		frame.resize((size_t)outwidth * outheight);
		for (int y = 0; y < outheight; y++) {
			uint32_t const * row = (uint32_t const *)(scan0 + (ptrdiff_t)map_y[(size_t)y] * pitch);
			uint32_t * target = frame.data() + (size_t)y * outwidth;
			for (int x = 0; x < outwidth; x++) {
				target[x] = row[map_x[(size_t)x]] | 0xFF000000u;
			}
		}

		if (twod) flat->Unlock2D(); else buffer->Unlock();
		return(true);
	};

	for (;;) {
		bool fresh = false;
		{
			std::unique_lock<std::mutex> guard(Lock);
			if (Quit) break;
			if (!HasRequest && !reader) {
				Wake.wait(guard, [this]() {return(Quit || HasRequest);});
				if (Quit) break;
			}
			if (HasRequest) {
				current = Request;
				HasRequest = false;
				fresh = true;
			}
		}

		auto fail_current = [&](void) {
			reader.Reset();
			std::lock_guard<std::mutex> guard(Lock);
			if (current.Id == WantedId) {
				FailedFlag = true;
			}
		};

		ComPtr<IMFSample> pendingsample;
		LONGLONG pendingstamp = 0;

		if (fresh) {
			if (!started || !open(current)) {
				fail_current();
				continue;
			}

			// Look at the picture where the stretch would begin and take another place if it is
			// black or flat, up to eight times; the last place tried is kept after that.
			bool interrupted = false;
			for (int attempt = 0; attempt < 8; attempt++) {
				pick(current);
				bool good = false;
				bool seen = false;
				for (int look = 0; look < 6 && !good; look++) {
					DWORD probeflags = 0;
					LONGLONG probestamp = 0;
					ComPtr<IMFSample> probe;
					if (FAILED(reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &probeflags, &probestamp, &probe))) break;
					if (probeflags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) break;
					if (probeflags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) read_type();
					if (!probe) continue;
					bool ok = false;
					bool dull = is_dull_sample(probe.Get(), ok);
					if (ok) {
						seen = true;
						good = !dull;
						if (good) {
							pendingsample.Swap(probe);
							pendingstamp = probestamp;
						}
					}
				}
				if (good || !seen) break;
				std::lock_guard<std::mutex> guard(Lock);
				if (Quit || HasRequest) {
					interrupted = true;
					break;
				}
			}
			if (interrupted) {
				continue;
			}
			if (!pendingsample) {
				PROPVARIANT position;
				InitPropVariantFromInt64(startposition, &position);
				reader->SetCurrentPosition(NoTimeFormat, position);
				PropVariantClear(&position);
			}
			clocked = false;
		}
		if (!reader) continue;

		LONGLONG stamp = 0;
		ComPtr<IMFSample> sample;
		if (pendingsample) {
			sample.Swap(pendingsample);
			stamp = pendingstamp;
		} else {
			DWORD flags = 0;
			HRESULT result = reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, nullptr, &flags, &stamp, &sample);
			if (FAILED(result)) {
				fail_current();
				continue;
			}
			if (flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) {
				read_type();
			}
			if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) {
				// Out of file: back to where the stretch began.
				PROPVARIANT position;
				InitPropVariantFromInt64(startposition, &position);
				if (FAILED(reader->SetCurrentPosition(NoTimeFormat, position))) {
					fail_current();
				}
				PropVariantClear(&position);
				clocked = false;
				continue;
			}
		}
		if (!sample) continue;

		// Convert before waiting so the scaled frame is ready at the exact presentation time.
		if (!convert(sample.Get(), current)) continue;

		// Hold the frame until its time, giving way at once to a newer request.
		// A jump of more than two seconds between neighbouring frames is a break in the file's
		// time line, not something to wait out, so the clock starts again from that frame.
		if (clocked && (stamp - lastframestamp > 20000000LL || stamp < lastframestamp - 20000000LL)) {
			clocked = false;
		}
		if (!clocked) {
			clocked = true;
			basetime = stamp;
			clockstart = std::chrono::steady_clock::now();
		}
		lastframestamp = stamp;
		LONGLONG delta100ns = stamp - basetime;
		if (delta100ns > 0) {
			auto due = clockstart + std::chrono::microseconds(delta100ns / 10);

			// A frame far behind its time after a decoder stall moves the clock instead of being
			// raced through, which would play the following frames fast.
			auto now = std::chrono::steady_clock::now();
			if (now - due > std::chrono::milliseconds(100)) {
				clockstart += now - due;
				due = now;
			}
			std::unique_lock<std::mutex> guard(Lock);
			Wake.wait_until(guard, due, [this]() {return(Quit || HasRequest);});
			if (Quit || HasRequest) continue;
		}

		{
			std::lock_guard<std::mutex> guard(Lock);
			if (current.Id == WantedId) {
				Latest.swap(frame);
				LatestNew = true;
				LatestId = current.Id;
				StartedFlag = true;
			}
		}
	}

	reader.Reset();
	if (started) MFShutdown();
	if (com) CoUninitialize();
}
