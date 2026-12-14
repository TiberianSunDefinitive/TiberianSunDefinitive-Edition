/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "zoomdemo.h"

#include "dbgprint.h"
#include "worldfilter.h"

#include <windows.h>

#include <cstdio>
#include <cwchar>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#pragma warning(push, 0)
#include "../thirdparty/bgfx.cmake/bimg/3rdparty/stb/stb_image.h"
#pragma warning(pop)


namespace {

struct DemoSlotType
{
	bool Tried = false;
	bool Found = false;
	ZoomDemoPictureType Picture;
};

DemoSlotType _Demo[WorldFilter::SCALER_COUNT];


/// <summary>
/// Reads Shell\<name> beside the executable (the Shell folder is never part of a mix) into 0xFFRRGGBB pixels.
/// </summary>
bool Load_Demo(char const * name, ZoomDemoPictureType & picture)
{
	wchar_t path[MAX_PATH * 2];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t * slash = wcsrchr(path, L'\\');
	if (slash != nullptr) slash[1] = L'\0'; else path[0] = L'\0';
	wcscat(path, L"Shell\\");
	size_t const length = wcslen(path);
	MultiByteToWideChar(CP_ACP, 0, name, -1, path + length, (int)(MAX_PATH * 2 - length));

	FILE * file = _wfopen(path, L"rb");
	if (file == nullptr) {
		DebugString("ZoomDemo: Shell\\%s is missing\n", name);
		return(false);
	}
	fseek(file, 0, SEEK_END);
	long const size = ftell(file);
	fseek(file, 0, SEEK_SET);
	std::vector<uint8_t> bytes((size_t)(size > 0 ? size : 0));
	bool const read = size > 0 && fread(bytes.data(), 1, bytes.size(), file) == bytes.size();
	fclose(file);
	if (!read) {
		return(false);
	}

	int width = 0;
	int height = 0;
	int channels = 0;
	stbi_uc * rgb = stbi_load_from_memory(bytes.data(), (int)bytes.size(), &width, &height, &channels, 3);
	if (rgb == nullptr || width <= 0 || height <= 0 || width > 4096 || height > 4096) {
		DebugString("ZoomDemo: Shell\\%s could not be read (%s)\n", name, rgb == nullptr ? stbi_failure_reason() : "size");
		if (rgb != nullptr) stbi_image_free(rgb);
		return(false);
	}
	picture.Width = width;
	picture.Height = height;
	picture.Pixels.resize((size_t)width * height);
	for (size_t at = 0; at < picture.Pixels.size(); at++) {
		stbi_uc const * p = rgb + at * 3;
		picture.Pixels[at] = 0xFF000000u | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2];
	}
	stbi_image_free(rgb);
	return(true);
}

}


ZoomDemoPictureType const * Zoom_Demo_Picture(int scaler)
{
	if (scaler < 0 || scaler >= WorldFilter::SCALER_COUNT) {
		return(nullptr);
	}
	DemoSlotType & slot = _Demo[scaler];
	if (!slot.Tried) {
		slot.Tried = true;
		char name[64];
		slot.Found = WorldFilter::Demo_File(scaler, name, sizeof(name)) && Load_Demo(name, slot.Picture);
	}
	return(slot.Found ? &slot.Picture : nullptr);
}
