/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "moviestill.h"

#include "rect.h"
#include "gamedirs.h"
#include "shelldraw.h"
#include "surface.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <string>


namespace {

int const SAMPLE_EVERY = 12;		// Frames between the frames weighed for the still.

struct StillType
{
	std::vector<uint32_t> Pixels;
	int Width = 0;
	int Height = 0;
};

std::map<std::string, StillType> Stills;
std::string Playing;
int FrameCount = 0;
StillType Best;
double BestScore = -1.0;


std::string Key_Of(char const * name)
{
	std::string key = name != nullptr ? name : "";
	for (char & ch : key) ch = (char)toupper((unsigned char)ch);
	size_t dot = key.rfind('.');
	if (dot != std::string::npos) key.erase(dot);
	size_t slash = key.find_last_of("\\/");
	if (slash != std::string::npos) key.erase(0, slash + 1);
	return(key);
}


std::string Cache_Path(std::string const & key)
{
	return("Cache\\Stills\\" + key + ".BMP");
}


bool Write_Bmp(std::string const & path, StillType const & still)
{
	std::string const cache_dir = User_File_Write_Name("Cache");
	std::string const stills_dir = User_File_Write_Name("Cache\\Stills");
	CreateDirectoryA(cache_dir.c_str(), nullptr);
	CreateDirectoryA(stills_dir.c_str(), nullptr);
	std::string const full = User_File_Write_Name(path.c_str());
	FILE * file = fopen(full.c_str(), "wb");
	if (file == nullptr) return(false);
	BITMAPFILEHEADER header = {};
	BITMAPINFOHEADER info = {};
	DWORD bytes = (DWORD)still.Width * still.Height * 4;
	header.bfType = 0x4D42;
	header.bfOffBits = sizeof(header) + sizeof(info);
	header.bfSize = header.bfOffBits + bytes;
	info.biSize = sizeof(info);
	info.biWidth = still.Width;
	info.biHeight = -still.Height;
	info.biPlanes = 1;
	info.biBitCount = 32;
	info.biCompression = BI_RGB;
	fwrite(&header, sizeof(header), 1, file);
	fwrite(&info, sizeof(info), 1, file);
	fwrite(still.Pixels.data(), 4, still.Pixels.size(), file);
	fclose(file);
	return(true);
}


bool Read_Bmp(std::string const & path, StillType & still)
{
	FILE * file = fopen(path.c_str(), "rb");
	if (file == nullptr) return(false);
	BITMAPFILEHEADER header = {};
	BITMAPINFOHEADER info = {};
	bool ok = fread(&header, sizeof(header), 1, file) == 1 && fread(&info, sizeof(info), 1, file) == 1
		&& header.bfType == 0x4D42 && info.biBitCount == 32 && info.biWidth > 0 && info.biWidth <= 4096
		&& info.biHeight < 0 && -info.biHeight <= 4096;
	if (ok) {
		still.Width = info.biWidth;
		still.Height = -info.biHeight;
		still.Pixels.resize((size_t)still.Width * still.Height);
		fseek(file, header.bfOffBits, SEEK_SET);
		ok = fread(still.Pixels.data(), 4, still.Pixels.size(), file) == still.Pixels.size();
	}
	fclose(file);
	return(ok);
}

}


void Movie_Still_Begin(char const * name)
{
	Playing = Key_Of(name);
	FrameCount = 0;
	Best = StillType();
	BestScore = -1.0;
}


/// <summary>
/// Weighs a frame as a still. The clearest picture wins: bright enough to see, with the most
/// variety in it, so fades, titles on black and blank frames lose out.
/// </summary>
void Movie_Still_Frame(Surface & surface, Rect const & area)
{
	if (Playing.empty()) return;
	if (FrameCount++ % SAMPLE_EVERY != SAMPLE_EVERY / 2) return;
	if (surface.Bytes_Per_Pixel() != 2 || area.Width <= 0 || area.Height <= 0) return;

	uint8_t const * base = (uint8_t const *)surface.Lock();
	if (base == nullptr) return;
	int stride = surface.Stride();
	bool is565 = Shell_Surface_Is_565();
	StillType still;
	still.Width = area.Width;
	still.Height = area.Height;
	still.Pixels.resize((size_t)area.Width * area.Height);
	double sum = 0.0;
	double square = 0.0;
	int samples = 0;
	for (int y = 0; y < area.Height; y++) {
		uint16_t const * row = (uint16_t const *)(base + (area.Y + y) * stride) + area.X;
		uint32_t * out = &still.Pixels[(size_t)y * area.Width];
		for (int x = 0; x < area.Width; x++) {
			unsigned p = row[x];
			unsigned r, g, b;
			if (is565) {
				r = (p >> 11) & 0x1F; g = (p >> 5) & 0x3F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
			} else {
				r = (p >> 10) & 0x1F; g = (p >> 5) & 0x1F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
			}
			out[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
			if (((x | y) & 3) == 0) {
				double luma = 0.299 * r + 0.587 * g + 0.114 * b;
				sum += luma;
				square += luma * luma;
				samples++;
			}
		}
	}
	surface.Unlock();
	if (samples == 0) return;

	double mean = sum / samples;
	double spread = square / samples - mean * mean;
	double score = mean < 30.0 ? spread * 0.1 : spread;
	if (score > BestScore) {
		BestScore = score;
		Best = std::move(still);
	}
}


void Movie_Still_End(void)
{
	if (!Playing.empty() && !Best.Pixels.empty() && BestScore > 0.0) {
		Write_Bmp(Cache_Path(Playing), Best);
		Stills[Playing] = std::move(Best);
	}
	Playing.clear();
	Best = StillType();
}


bool Movie_Still_Get(char const * name, std::vector<uint32_t> & pixels, int & width, int & height)
{
	std::string key = Key_Of(name);
	if (key.empty()) return(false);
	auto found = Stills.find(key);
	if (found == Stills.end()) {
		StillType still;
		std::string const rel = Cache_Path(key);
		bool loaded = Read_Bmp(User_File_Write_Name(rel.c_str()), still) || Read_Bmp(rel, still);
		if (!loaded) {
			std::string data = Data_Directory_Name();
			if (!data.empty()) {
				if (data.back() != '\\' && data.back() != '/') data += '\\';
				loaded = Read_Bmp(data + rel, still);
			}
		}
		if (!loaded) return(false);
		found = Stills.emplace(key, std::move(still)).first;
	}
	pixels = found->second.Pixels;
	width = found->second.Width;
	height = found->second.Height;
	return(true);
}
