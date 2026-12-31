/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * Retired GPU compute voxel rasteriser and HD\Voxels\*.VXL sidecar loader (gpuvoxel.h).
 *
 * Stock vehicles and aircraft now render permanently through the 3D mesh pipeline (Vehicle3D),
 * and custom mod voxels without a 3D mesh fall back to the CPU voxel cache + VoxelTc true-colour
 * companion path. All runtime cs_vox* compute shaders, scratch/depth/hi-page VRAM allocations,
 * and HD\Voxels sidecar disk probes stay inactive while keeping every exported GpuVoxel_* link
 * symbol as a clean no-op.
 */

#include "always.h"

#include "gpuvoxel.h"

extern VoxelLibrary * (*VoxelDraw_Resolve_Hook)(VoxelLibrary * library);	// voxdrsys.cpp

namespace {

[[maybe_unused]] VoxelLibrary * Resolve_Hd_Library(VoxelLibrary * lib)
{
	return lib;
}


[[maybe_unused]] bool Init_Once(void)
{
	return false;
}


[[maybe_unused]] bool Init_Hi_Once(void)
{
	return false;
}

}	// namespace


bool GpuVoxel_Available(void)
{
	return false;
}


int GpuVoxel_Open_Job(Rect const * /*clip*/)
{
	return -1;
}


int GpuVoxel_Sub_Job(void)
{
	return -1;
}


bool GpuVoxel_Close_Job(int /*job*/)
{
	return false;
}


int GpuVoxel_Capture_Job(void)
{
	return -1;
}


void GpuVoxel_Capture_Fail(void)
{
}


void GpuVoxel_Set_Depth(int /*job*/, bool /*on*/)
{
}


bool GpuVoxel_Job_Depth(int /*job*/)
{
	return false;
}


bool GpuVoxel_Depth_Page(uint16_t * /*tex_idx*/, int * /*size*/)
{
	return false;
}


bool GpuVoxel_Add_Component(int /*job*/, VoxelGpuRender const & /*render*/, int /*x*/, int /*y*/)
{
	return false;
}


bool GpuVoxel_Job_Image(int /*job*/, Rect & /*image*/)
{
	return false;
}


void GpuVoxel_Begin_Frame(void)
{
}


void GpuVoxel_Bake(void)
{
}


bool GpuVoxel_Job_Place(int /*job*/, int & /*page_x*/, int & /*page_y*/)
{
	return false;
}


bool GpuVoxel_Job_Hi(int /*job*/, int & /*hi_x*/, int & /*hi_y*/, int & /*scale*/)
{
	return false;
}


bool GpuVoxel_Hi_Page(uint16_t * /*tex_idx*/, int * /*width*/, int * /*height*/, int * /*scale*/)
{
	return false;
}


void GpuVoxel_Submit(uint16_t /*view*/)
{
}


void GpuVoxel_Log(void)
{
}


void GpuVoxel_Shutdown(void)
{
	if (VoxelDraw_Resolve_Hook == &Resolve_Hd_Library) {
		VoxelDraw_Resolve_Hook = nullptr;
	}
}
