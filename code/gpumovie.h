/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// GPU reconstruction of colour mode 4 VQA movie frames. A persistent RGBA8 target holds the
// movie picture; each raw frame is drawn into it by fs_vqa_decode. Presentation only: nothing
// here reads or writes simulation state, and every call is made on the bgfx API thread.
// Stage A keeps the target unseen and uses it to prove parity with the CPU decoder.

#pragma once

#include <cstdint>

#include "vqaraw.h"

/// <summary>
/// Creates the program and its uniforms. Returns false, leaving the module idle, when the
/// shaders are not built in or the renderer has no embedded shader set.
/// </summary>
bool GpuMovie_Init(void);
void GpuMovie_Shutdown(void);

/// <summary>
/// Names the view that draws the target and the later view that copies it back. Both must
/// render before any view that would show the movie.
/// </summary>
void GpuMovie_Set_Views(uint16_t decode_view, uint16_t read_view);

bool GpuMovie_Available(void);

/// <summary>
/// True while a movie is being drawn or its parity summary has not been logged yet.
/// </summary>
bool GpuMovie_Busy(void);

/// <summary>
/// Starts a movie on a cleared target of width by height pixels. With parity on, the target is
/// read back after each frame and compared to the CPU picture given to GpuMovie_Parity_Frame.
/// </summary>
bool GpuMovie_Begin(char const * name, int width, int height, bool parity);

/// <summary>
/// Draws one raw frame into the target. Frames the module cannot draw are counted and left out.
/// </summary>
void GpuMovie_Submit(VqaRawFrame const & frame);

/// <summary>
/// Ends the movie. The parity summary is logged once the last read-back has arrived.
/// </summary>
void GpuMovie_End(void);

/// <summary>
/// Queues the comparison of the target, as it stands after the last submitted frame, with the
/// CPU decoder's picture of the same frame. pixels is width by height 16 bit words, pitch_pixels
/// apart, in RGB565, or RGB555 when rgb555 is set.
/// </summary>
void GpuMovie_Parity_Frame(uint16_t const * pixels, int pitch_pixels, int width, int height, bool rgb555);

/// <summary>
/// Called by the renderer after each bgfx::frame with the number of the frame it completed.
/// </summary>
void GpuMovie_On_Frame_End(uint32_t completed_bgfx_frame);
