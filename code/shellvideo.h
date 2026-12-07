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
// fitted to the size the caller asked for, covering it with the overflow cropped. A place to start
// is only taken if its picture is not black or flat.

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct IMFAttributes;

// Configures Media Foundation source reader attributes to decode shell preview video in
// software (RGB32 on CPU) without DXVA hardware transforms or a D3D device manager.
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
		// from there again. Frames come out width by height.
		void Play(std::wstring const & path, double startmin, double startmax, double seconds, int width, int height);

		// Copies the newest frame into pixels (0xAARRGGBB, width * height) if there is one the
		// caller has not taken yet.
		bool Fetch(std::vector<uint32_t> & pixels);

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
		bool LatestNew;
		unsigned LatestId;
		unsigned WantedId;
		std::atomic<bool> FailedFlag;
		std::atomic<bool> StartedFlag;
};
