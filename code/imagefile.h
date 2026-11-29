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

#include <cstdint>
#include <vector>

/// Writes top-down 24-bit BGR rows as a JPEG. quality is 1 to 100.
bool Image_Write_Jpeg(char const * path, int width, int height, uint8_t const * bgr, int stride, int quality);

/// Reads a JPEG, PNG or BMP into 0xAARRGGBB pixels, top-down.
bool Image_Read(char const * path, std::vector<uint32_t> & pixels, int & width, int & height);

#endif
