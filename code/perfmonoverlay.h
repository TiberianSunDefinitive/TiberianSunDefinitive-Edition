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

namespace PerfMonOverlay {

struct FrameBuffer
{
	uint32_t const * Pixels = nullptr;	// Premultiplied BGRA8 (little-endian: B, G, R, A).
	int Width = 0;
	int Height = 0;
	int X = 0;
	int Y = 0;
	bool Dirty = false;
	bool Active = false;
};

FrameBuffer Update_If_Due(int viewport_w, int viewport_h, bool clip_badge_active);
void Release(void);

}	// namespace PerfMonOverlay
