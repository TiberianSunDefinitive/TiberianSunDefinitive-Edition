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

// The arithmetic behind transientbuf.h, free of bgfx so a test can run it.
namespace TransientBuf {

/// Most quads one batch may hold: four vertices each must stay inside the 16-bit indices (4 x 16000 = 64000 < 65536).
constexpr int MAX_QUADS_PER_BATCH = 16000;

/// What an availability answer really is: never more than was asked for. A larger answer is a wrapped
/// one and means the buffer is exhausted.
constexpr uint32_t Sane_Avail(uint32_t answer, uint32_t wanted)
{
	return answer > wanted ? 0u : answer;
}

/// bgfx's own answer for a buffer of max_bytes of which used_bytes are taken, a request of wanted
/// elements of stride bytes: the offset is rounded up to the stride before the end is clamped, and
/// that rounded offset can lie past the end, so the unsigned difference wraps.
constexpr uint32_t Bgfx_Avail(uint32_t used_bytes, uint32_t wanted, uint32_t stride, uint32_t max_bytes)
{
	uint32_t const offset = (used_bytes + stride - 1u) / stride * stride;
	uint32_t end = offset + wanted * stride;
	end = end < max_bytes ? end : max_bytes;
	return (end - offset) / stride;
}

}	// namespace TransientBuf
