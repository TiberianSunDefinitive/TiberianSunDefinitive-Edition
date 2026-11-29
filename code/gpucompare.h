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

bool GpuCompare_Init(void);
void GpuCompare_Shutdown(void);
void GpuCompare_Set_Interval(int interval);
int GpuCompare_Get_Interval(void);
bool GpuCompare_Should_Capture(int frame);

uint16_t * GpuCompare_Begin_Cpu_Reference(
	int frame,
	int map_x,
	int src_w,
	int src_h,
	int src_pitch_bytes,
	void const * src_pixels,
	int tac_x,
	int tac_y,
	int tac_w,
	int tac_h,
	int * out_ref_pitch);

// Only called by bgfx renderer translation units.
void GpuCompare_On_Post_Scene(uint16_t blit_view_id, uint16_t scene_tex_idx, int frame_w, int frame_h);
void GpuCompare_On_Frame_End(uint32_t completed_bgfx_frame);
