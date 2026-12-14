/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <vector>

/*
 * The Developer page's demo pictures of the experimental zoom filters: Shell\ZOOMDEMO_<name>.PNG
 * (worldfilter.h Demo_File), cut from game captures at 2x zoom made with each filter on, so the
 * pictures are the real shaders' output. Shell art only: nothing here reaches the game or the GPU.
 */
struct ZoomDemoPictureType
{
	int Width = 0;
	int Height = 0;
	std::vector<uint32_t> Pixels;	// 0xFFRRGGBB, rows top down, as ShellCanvasClass::Draw_Pixels takes them.
};

// The demo picture of a filter, read once and kept; nullptr when its file is missing or unreadable.
ZoomDemoPictureType const * Zoom_Demo_Picture(int scaler);
