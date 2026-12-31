/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// GPU reconstruction, codec-aware restoration, and full-screen presentation of VQA and MP4
// movie frames. Colour mode 4 VQAs decode into a persistent native RGBA8 target via
// fs_vqa_decode; optional restoration passes (fs_vqa_restore) smooth VPTR block seams and
// checkerboard dithering before contrast-adaptive sharpening, and fs_vqa_present scales the
// result into the scene target beneath premultiplied RGBA8 captions and skip overlays.
// Presentation only: nothing here reads or writes simulation state, and every call is made
// on the bgfx API thread.

#pragma once

#include <cstdint>

#include "vqaraw.h"

/// <summary>
/// Creates the movie shader programs and uniforms. Returns false, leaving the module idle,
/// when the shaders are not built in or the renderer has no embedded shader set.
/// </summary>
bool GpuMovie_Init(void);
void GpuMovie_Shutdown(void);

/// <summary>
/// Names the views used by GPU movie decode, restoration, CAS, scene present, and parity
/// read-back. The first four must render in ascending order strictly before VIEW_PRESCALE /
/// VIEW_PRESENT, and read_view must stay strictly after decode_view.
/// </summary>
void GpuMovie_Set_Views(uint16_t decode_view, uint16_t restore_view, uint16_t cas_view, uint16_t show_view, uint16_t read_view);

bool GpuMovie_Available(void);

/// <summary>
/// True while a movie is active or its parity read-backs have not all completed yet.
/// </summary>
bool GpuMovie_Busy(void);

/// <summary>
/// True between GpuMovie_Begin and GpuMovie_End (cleared if the graphics device shuts down).
/// </summary>
bool GpuMovie_Is_Active(void);

/// <summary>
/// Starts a GPU movie session of width by height source pixels. With parity on, the raw
/// decoded colour mode 4 target is read back and compared to the CPU surface each frame.
/// </summary>
bool GpuMovie_Begin(char const * name, int width, int height, bool parity);

/// <summary>
/// Draws one raw colour mode 4 VQA frame into the persistent target and updates the
/// persistent block-ID texture for seam-aware deblocking.
/// </summary>
void GpuMovie_Submit(VqaRawFrame const & frame);

/// <summary>
/// True when a raw colour mode 4 frame was submitted since the last present completed.
/// </summary>
bool GpuMovie_Raw_Submitted_This_Present(void);

/// <summary>
/// Uploads a 16-bit CPU-decoded frame (MP4 replacement, non-mode-4 VQA, or fallback frame)
/// into the fallback RGBA8 texture so it can still be scaled and presented on the GPU.
/// </summary>
bool GpuMovie_Upload_Fallback(uint16_t const * pixels, int pitch_pixels, int width, int height, bool rgb555);

/// <summary>
/// Sets the destination rectangle (in game frame coordinates), MovieView::Filter mode, and
/// optional scanline strength for the next present.
/// </summary>
void GpuMovie_Set_Present(int dest_x, int dest_y, int dest_w, int dest_h, int filter_mode, float scanline_strength);

/// <summary>
/// Updates or clears the premultiplied RGBA8 caption overlay composited over the movie.
/// </summary>
void GpuMovie_Set_Caption_Overlay(int x, int y, int width, int height, uint8_t const * rgba_premul);
void GpuMovie_Clear_Caption_Overlay(void);

/// <summary>
/// Updates or clears the premultiplied RGBA8 multiplayer skip-vote overlay.
/// </summary>
void GpuMovie_Set_Skip_Overlay(int x, int y, int width, int height, uint8_t const * rgba_premul);
void GpuMovie_Clear_Skip_Overlay(void);

/// <summary>
/// Arms GPU movie presentation for the next Backend_Submit_Present call (mirroring GpuShell_Arm).
/// </summary>
void GpuMovie_Arm(bool armed);
bool GpuMovie_Armed(void);

/// <summary>
/// Runs restoration/CAS passes as needed and draws the movie plus overlays into scene_fbo_idx.
/// Returns true if the scene target was written.
/// </summary>
bool GpuMovie_Submit_Present(uint16_t scene_fbo_idx, int frame_w, int frame_h);

/// <summary>
/// Ends the movie. Parity summaries are logged once the last read-back arrives.
/// </summary>
void GpuMovie_End(void);

/// <summary>
/// Queues the comparison of the raw decoded target against the CPU picture of the same frame.
/// </summary>
void GpuMovie_Parity_Frame(uint16_t const * pixels, int pitch_pixels, int width, int height, bool rgb555);

/// <summary>
/// Called by the renderer after each bgfx::frame with the completed frame number.
/// </summary>
void GpuMovie_On_Frame_End(uint32_t completed_bgfx_frame);
