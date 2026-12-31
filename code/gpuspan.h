/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <bgfx/bgfx.h>

#include <cstdint>

// Live 4x SPAN (Swift Parameter-free Attention Network) movie super-resolution in pure bgfx
// compute shaders (D3D11, D3D12, Vulkan; zero external ML runtimes).
//
// Weights (4x-ClearRealityV1 and 4x-ClearRealityV1_Soft, Apache-2.0, ~833 KB FP16 each) are
// embedded as RCDATA and uploaded lazily only when an AI movie filter preset is selected.

bool GpuSpan_Init(void);
void GpuSpan_Shutdown(void);
bool GpuSpan_Available(void);
void GpuSpan_Release_Stream(void);

// Runs or reuses the 4x SPAN super-resolution texture (src_w*4 x src_h*4 RGBA8) in `view`.
// Only dispatches compute passes when `force_rerun` is true or dimensions/variant changed,
// so display refreshes between 15 fps VQA frames reuse the cached output texture for free.
bgfx::TextureHandle GpuSpan_Run(
	bgfx::ViewId view,
	bgfx::TextureHandle src_tex,
	int src_w,
	int src_h,
	int variant,
	bool force_rerun);
