/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Plays a stretch of an ordinary video file (the upscaled cutscenes are MP4) without sound, for
// the backgrounds of the v2 menus. The system's Media Foundation does the decoding, on a thread
// of its own, so the menu never waits for a frame. The newest frame is handed over already
// fitted to the size the caller asked for, covering it with the overflow cropped, or, asked for the
// file's own size, as the decoder's NV12 planes for the GPU to convert. A place to start is only taken
// if its picture is not black or flat.

#pragma once

#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct IMFAttributes;
struct IMFSourceReader;
struct IMFMediaBuffer;
struct IMFMediaType;

struct ShellVideoFormatType {
	int SourceWidth = 0;
	int SourceHeight = 0;
	long Stride = 0;
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
	bool Bt709 = true;
	bool FullRange = false;

	void Read(IMFSourceReader * reader, IMFMediaType * type);
	bool Copy_Nv12(IMFMediaBuffer * buffer, std::vector<uint8_t> & planes) const;
};

// Configures Media Foundation source reader attributes to decode shell preview video in
// software (RGB32 or NV12 on the CPU) without DXVA hardware transforms or a D3D device manager.
bool Shell_Video_Configure_Reader_Attributes(IMFAttributes * attributes);

// Is a frame (0xAARRGGBB) too dark, or too much of one flat colour, to be worth showing? Sampled
// on a coarse grid, so it is cheap enough for every frame.
inline bool Shell_Frame_Is_Dull(uint32_t const * pixels, int width, int height)
{
	if (pixels == nullptr || width <= 0 || height <= 0) return(true);
	unsigned long long sum = 0;
	unsigned long long square = 0;
	int count = 0;
	for (int gy = 0; gy < 18; gy++) {
		int y = (int)((long long)(gy * 2 + 1) * height / 36);
		for (int gx = 0; gx < 32; gx++) {
			int x = (int)((long long)(gx * 2 + 1) * width / 64);
			uint32_t pixel = pixels[(size_t)y * width + x];
			unsigned luma = (((pixel >> 16) & 0xFF) * 54 + ((pixel >> 8) & 0xFF) * 183 + (pixel & 0xFF) * 19) >> 8;
			sum += luma;
			square += (unsigned long long)luma * luma;
			count++;
		}
	}
	double mean = (double)sum / count;
	double variance = (double)square / count - mean * mean;
	return(mean < 14.0 || variance < 36.0);
}

// The same test on the luma plane of a YUV frame (NV12's first plane), pitch bytes apart. Limited range luma
// (16-235) is stretched to 0-255 first, so the thresholds mean the same as for RGB.
inline bool Shell_Frame_Is_Dull_Luma(uint8_t const * luma, int pitch, int width, int height, bool fullrange)
{
	if (luma == nullptr || width <= 0 || height <= 0) return(true);
	unsigned long long sum = 0;
	unsigned long long square = 0;
	int count = 0;
	for (int gy = 0; gy < 18; gy++) {
		int y = (int)((long long)(gy * 2 + 1) * height / 36);
		for (int gx = 0; gx < 32; gx++) {
			int x = (int)((long long)(gx * 2 + 1) * width / 64);
			int v = luma[(size_t)y * pitch + x];
			if (!fullrange) v = (v - 16) * 255 / 219;
			unsigned const l = (unsigned)(v < 0 ? 0 : v > 255 ? 255 : v);
			sum += l;
			square += (unsigned long long)l * l;
			count++;
		}
	}
	double mean = (double)sum / count;
	double variance = (double)square / count - mean * mean;
	return(mean < 14.0 || variance < 36.0);
}


// A decoded NV12 frame (the luma plane, then the interleaved Cb Cr plane at half size) cut to its picture
// area: x, y, width and height are made even, and the rows are copied out pitch-free into out (width * height
// bytes of luma, then width * height / 2 of chroma). frameheight is the decoder's plane height (1088 for a
// 1080 picture), which is where the chroma plane begins. False when the area does not fit the buffer.
inline bool Shell_Nv12_Extract(uint8_t const * base, size_t length, int pitch, int frameheight, int x, int y, int width, int height, std::vector<uint8_t> & out)
{
	x &= ~1;
	y &= ~1;
	width &= ~1;
	height &= ~1;
	if (base == nullptr || pitch <= 0 || frameheight <= 0 || x < 0 || y < 0 || width <= 0 || height <= 0) return(false);
	if (x + width > pitch || y + height > frameheight) return(false);
	size_t const chroma = (size_t)pitch * (size_t)frameheight;
	if (length < chroma + (size_t)pitch * (size_t)((frameheight + 1) / 2)) return(false);
	out.resize((size_t)width * height * 3 / 2);
	for (int row = 0; row < height; row++) {
		std::memcpy(out.data() + (size_t)row * width, base + (size_t)(y + row) * pitch + x, (size_t)width);
	}
	uint8_t * uv = out.data() + (size_t)width * height;
	for (int row = 0; row < height / 2; row++) {
		std::memcpy(uv + (size_t)row * width, base + chroma + (size_t)(y / 2 + row) * pitch + x, (size_t)width);
	}
	return(true);
}


// YUV to RGB as the holotable's layer shader does it (fs_shell_layer.sc mode 4), for the tests: BT.709 or BT.601,
// limited (16-235 / 16-240) or full range. Out: 0..255, rounded and clamped.
inline void Shell_Yuv_To_Rgb(int y, int cb, int cr, bool bt709, bool fullrange, int & r, int & g, int & b)
{
	double const yy = fullrange ? y / 255.0 : (y - 16) / 219.0;
	double const u = fullrange ? (cb - 128) / 255.0 : (cb - 128) / 224.0;
	double const v = fullrange ? (cr - 128) / 255.0 : (cr - 128) / 224.0;
	double rr, gg, bb;
	if (bt709) {
		rr = yy + 1.5748 * v;
		gg = yy - 0.187324 * u - 0.468124 * v;
		bb = yy + 1.8556 * u;
	} else {
		rr = yy + 1.402 * v;
		gg = yy - 0.344136 * u - 0.714136 * v;
		bb = yy + 1.772 * u;
	}
	auto q = [](double c) {c = c * 255.0 + 0.5; return(c < 0.0 ? 0 : c > 255.0 ? 255 : (int)c);};
	r = q(rr);
	g = q(gg);
	b = q(bb);
}


// A save always opens on the same frame. Spread retries across the interior of the
// clip so a fade does not leave a black preview.
inline int Shell_Still_Frame(int frames, uint32_t seed, unsigned attempt)
{
	if (frames <= 1) return(0);
	uint32_t const pick = (seed % 800u + attempt * 317u) % 800u + 100u;
	return((int)((uint64_t)pick * frames / 1000u));
}


// A silent preview retains at most 24 native frames and 24 MiB of decoded pixels.
struct ShellMovieLoopType
{
	struct Reader
	{
		virtual ~Reader() = default;
		virtual bool Advance(ShellMovieLoopType & loop) = 0;
	};

	std::unique_ptr<Reader> Decoder;
	std::vector<std::vector<uint32_t>> Frames;
	int Width = 0;
	int Height = 0;
	float Fps = 0;

	static int Frame_Limit(int width, int height)
	{
		if (width <= 0 || height <= 0 || width > 1280 || height > 960) return(0);
		size_t const count = (24u * 1024 * 1024 / sizeof(uint32_t)) / ((size_t)width * height);
		return(count < 24 ? (int)count : 24);
	}

	void Advance(void)
	{
		if (Decoder && !Decoder->Advance(*this)) Decoder.reset();
	}

	int Frame_Index(double elapsed_seconds) const
	{
		double const frame = elapsed_seconds * Fps;
		if (Frames.size() < 2 || frame <= 0 || !std::isfinite(frame)) return(0);
		if (Decoder && frame >= Frames.size()) return((int)Frames.size() - 1);
		return((int)std::fmod(frame, (double)Frames.size()));
	}
};


// Expand a VQA or save preview pixel to opaque ARGB.
inline uint32_t Shell_Still_Pixel(uint16_t p, bool is565)
{
	unsigned const r = (p >> (is565 ? 11 : 10)) & 31;
	unsigned const g = (p >> 5) & (is565 ? 63 : 31);
	unsigned const b = p & 31;
	unsigned const green = is565 ? (g << 2) | (g >> 4) : (g << 3) | (g >> 2);
	return(0xFF000000u | ((r << 3 | r >> 2) << 16) | (green << 8) | (b << 3 | b >> 2));
}


// The same test on a 16-bit frame as a VQA decodes it (RGB565, or RGB555), pitch pixels apart.
inline bool Shell_Frame_Is_Dull_16(uint16_t const * pixels, int pitch, int width, int height, bool rgb555)
{
	if (pixels == nullptr || width <= 0 || height <= 0) return(true);
	unsigned long long sum = 0;
	unsigned long long square = 0;
	int count = 0;
	for (int gy = 0; gy < 18; gy++) {
		int y = (int)((long long)(gy * 2 + 1) * height / 36);
		for (int gx = 0; gx < 32; gx++) {
			int x = (int)((long long)(gx * 2 + 1) * width / 64);
			unsigned const p = pixels[(size_t)y * pitch + x];
			unsigned const r = rgb555 ? ((p >> 10) & 0x1F) << 3 : ((p >> 11) & 0x1F) << 3;
			unsigned const g = rgb555 ? ((p >> 5) & 0x1F) << 3 : ((p >> 5) & 0x3F) << 2;
			unsigned const b = (p & 0x1F) << 3;
			unsigned luma = (r * 54 + g * 183 + b * 19) >> 8;
			sum += luma;
			square += (unsigned long long)luma * luma;
			count++;
		}
	}
	double mean = (double)sum / count;
	double variance = (double)square / count - mean * mean;
	return(mean < 14.0 || variance < 36.0);
}


class ShellVideoClass
{
	public:
		ShellVideoClass(void);
		~ShellVideoClass(void);

		// Stops the background decoding worker and releases the active source reader.
		void Stop(void);

		// Starts a new stretch of a file, dropping whatever was playing. The stretch begins at a
		// random place between startmin and startmax (fractions of the file's length), early
		// enough that seconds of it remain; the file is played from there and, should it run out,
		// from there again. Frames come out width by height, cropped to cover it; with width or
		// height 0 they come out at the file's own size, whole (the holotable scales them on the GPU).
		void Play(std::wstring const & path, double startmin, double startmax, double seconds, int width, int height);

		// Copies the newest frame into pixels (0xAARRGGBB, width * height) if there is one the
		// caller has not taken yet. Only for a stretch played at a given size.
		bool Fetch(std::vector<uint32_t> & pixels);

		// A stretch played at the file's own size (width or height 0) is decoded to NV12 and handed over
		// as the decoder gives it, for the GPU to convert (decision 18): the newest frame is swapped into
		// planes (Shell_Nv12_Extract's layout: width * height luma, then width * height / 2 Cb Cr), with
		// its size and colour space (BT.709 or BT.601, full or limited range).
		bool Fetch_Nv12(std::vector<uint8_t> & planes, int & width, int & height, bool & bt709, bool & fullrange);

		// Test only (HoloShot): holds the stretch's clock while paused, so a capture that takes a while
		// does not let the video run on; unpausing moves the clock on by the time paused.
		void Pause(bool paused);

		// Could the file not be opened or decoded? Checked after Play.
		bool Failed(void) const {return(FailedFlag);}

		// Has any frame of the current stretch arrived?
		bool Started(void) const {return(StartedFlag);}

	private:
		void Run(void);

		struct RequestType
		{
			std::wstring Path;
			double StartMin = 0.0;
			double StartMax = 1.0;
			double Seconds = 10.0;
			int Width = 0;
			int Height = 0;
			unsigned Id = 0;
		};

		std::thread Worker;
		std::mutex Lock;
		std::condition_variable Wake;
		bool Quit;
		bool HasRequest;
		RequestType Request;
		unsigned NextId;

		// The frame being handed over, and which stretch it belongs to.
		std::vector<uint32_t> Latest;
		std::vector<uint8_t> LatestPlanes;
		bool LatestBt709 = true;
		bool LatestFull = false;
		bool Paused = false;
		std::chrono::steady_clock::time_point PausedAt;
		std::chrono::steady_clock::duration PausedFor{};	// the time spent paused, all told
		int LatestWidth = 0;
		int LatestHeight = 0;
		bool LatestNew;
		unsigned LatestId;
		unsigned WantedId;
		std::atomic<bool> FailedFlag;
		std::atomic<bool> StartedFlag;
};
