/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "dbgprint.h"
#include "transientmath.h"

#include <bgfx/bgfx.h>

#include <cstdint>

/// Checked transient buffer availability. bgfx answers an availability query from the buffer
/// offset rounded up to the layout's stride. Once a frame has used nearly all of its transient
/// vertex buffer, that rounded offset can lie past the end and the unsigned difference wraps, so
/// the answer is far more than was asked for. Every caller sizes its allocation and draw from
/// the answer, so a wrapped answer draws from memory the frame never filled.
namespace TransientBuf {

inline void Note_Wrapped(char const * what, uint32_t answer, uint32_t wanted)
{
	static unsigned noted = 0;
	if (noted < 8u) {
		noted++;
		DebugString("[GPU] transient %s answer %u for %u wanted: buffer exhausted, request refused\n", what, answer, wanted);
	}
}

/// Vertices of the layout that can still be allocated this frame, at most wanted.
inline uint32_t Avail_Vertices(uint32_t wanted, bgfx::VertexLayout const & layout)
{
	uint32_t const answer = bgfx::getAvailTransientVertexBuffer(wanted, layout);
	if (answer > wanted) {
		Note_Wrapped("vertex", answer, wanted);
	}
	return Sane_Avail(answer, wanted);
}

/// 16-bit indices that can still be allocated this frame, at most wanted.
inline uint32_t Avail_Indices(uint32_t wanted)
{
	uint32_t const answer = bgfx::getAvailTransientIndexBuffer(wanted);
	if (answer > wanted) {
		Note_Wrapped("index", answer, wanted);
	}
	return Sane_Avail(answer, wanted);
}

/// 32-bit indices that can still be allocated this frame, at most wanted.
inline uint32_t Avail_Indices32(uint32_t wanted)
{
	uint32_t const answer = bgfx::getAvailTransientIndexBuffer(wanted, true);
	if (answer > wanted) {
		Note_Wrapped("index32", answer, wanted);
	}
	return Sane_Avail(answer, wanted);
}

/// Did the allocation give what was asked? Bytes granted, never the count asked for, decide what may be written and drawn.
inline bool Granted(bgfx::TransientVertexBuffer const & vb, bgfx::TransientIndexBuffer const & ib, int count, uint32_t vertices_each, uint32_t indices_each, uint32_t stride)
{
	return count > 0 && vb.data != nullptr && ib.data != nullptr
		&& vb.size >= static_cast<uint32_t>(count) * vertices_each * stride
		&& ib.size >= static_cast<uint32_t>(count) * indices_each * 2u;
}

}	// namespace TransientBuf
