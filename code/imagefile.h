/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#ifndef IMAGEFILE_H
#define IMAGEFILE_H

#include "screencaplogic.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

/// Formats the relative screenshot filename (SCRN0000.png).
inline std::string Image_Format_Screenshot_Name(int index)
{
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), "SCRN%04d.png", index);
	return(std::string(buffer));
}

/// Formats the HUD notification text for a screenshot capture result using localized templates.
/// Only the relative filename (basename) is shown on success.
inline std::string Image_Format_Screenshot_Message(bool ok, char const * saved_fmt, char const * failed_text, char const * relative_name)
{
	if (ok && saved_fmt != nullptr && relative_name != nullptr && relative_name[0] != '\0') {
		char buffer[256];
		std::snprintf(buffer, sizeof(buffer), saved_fmt, relative_name);
		return(std::string(buffer));
	}
	return(std::string(failed_text != nullptr ? failed_text : "Screenshot capture failed."));
}

/// Writes top-down 24-bit BGR rows as a JPEG. quality is 1 to 100.
bool Image_Write_Jpeg(char const * path, int width, int height, uint8_t const * bgr, int stride, int quality);

/// Writes top-down 24-bit BGR rows as a lossless PNG. Deletes any partial output file on failure.
bool Image_Write_Png(char const * path, int width, int height, uint8_t const * bgr, int stride);

/// Reads a JPEG, PNG or BMP into 0xAARRGGBB pixels, top-down.
bool Image_Read(char const * path, std::vector<uint32_t> & pixels, int & width, int & height);

/// Reads a JPEG, PNG or BMP from an in-memory buffer into 0xAARRGGBB pixels, top-down.
bool Image_Read_Memory(uint8_t const * data, size_t size, std::vector<uint32_t> & pixels, int & width, int & height);

/// Builds a bottom-up 24-bit CF_DIB payload from top-down 24-bit BGR rows without opening the clipboard.
inline bool Image_Build_Dib24(int width, int height, uint8_t const * top_down_bgr, int src_stride, std::vector<uint8_t> & out_dib)
{
	return(ScreenCapLogic::Build_Dib24(width, height, top_down_bgr, src_stride, out_dib));
}

/// Returns the current local wall-clock timestamp for presentation-only file naming.
ScreenCapLogic::Timestamp Image_Current_Local_Timestamp(void);

/// Releases the calling thread's cached WIC factory and COM initialization before thread exit.
void Image_Shutdown_Thread(void);

#endif
