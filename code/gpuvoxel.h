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

class VoxelLibrary;
struct VoxelGpuRender;
template<class T> class TRect;
typedef TRect<int> Rect;

/*
 * GPU voxels (modernization/docs/gpu_voxels.md). GPU world view, true-colour frames only.
 * Render-only: reads the voxel art and the draw's own transforms at record time, never reads
 * anything back, never touches simulation state.
 *
 * Each voxel section is uploaded once (position, colour, normal and its place in the CPU
 * drawer's walk). A vehicle drawn this way is not rasterised on the CPU and not cached: per
 * frame the CPU only prepares what VoxelDrawSystem::Render would (corners, 8.8 projection,
 * shading tables; voxdrsys.h Render_Gpu), and compute passes on the GPU write the image the
 * CPU drawer would have made, pixel for pixel (walk order, two-pixel splats, pinhole fill,
 * turret composition), into a reserved quadrant of the true-colour voxel page. The sprite pass
 * then draws it exactly like a true-colour voxel twin (same record, colour table, light, depth,
 * blend, weathering, hidden-object outline).
 *
 * Capture: a job is one image (a vehicle's body, or body, turret and barrel composed). While a
 * job is open (GpuVoxel_Capture_Job() >= 0) TechnoClass::Draw_Voxel adds components instead
 * of rendering, and the blits that would draw the image record it from the job
 * (gpusprite.h GpuSprite_Record_Gpu_Voxel_*). Anything that cannot be done marks the job
 * failed; its records are then never drawn, and the caller draws the object again on the CPU.
 */

// Compute support, programs, buffers and the voxel page are there. False with the view off.
bool GpuVoxel_Available(void);

// A job: open, capture, close. Close returns true when nothing failed (the job will be drawn).
// clip: the job's source surface rectangle (the turret compositor's surface) or none (nullptr).
int GpuVoxel_Open_Job(Rect const * clip);
bool GpuVoxel_Close_Job(int job);
// One more image of the open job's object (each draw straight to the view is its own image, in its
// own source space); fails and finishes with the open job. -1 when no job is open.
int GpuVoxel_Sub_Job(void);
int GpuVoxel_Capture_Job(void);
void GpuVoxel_Capture_Fail(void);

/*
 * Per-pixel depth (docs/gpu_voxels.md section 10): records of an object whose job has it on
 * write each pixel's own depth (the winning voxel's ground row and height) instead of the stepped
 * record depth. Set on the job or any image of it; Job_Depth is false when the depth page is
 * missing. Depth_Page: the page (bgfx texture index) and its size; the voxel page quadrant's
 * pixel (x, y) is the depth page's (x - quadrant x, y - quadrant y).
 */
void GpuVoxel_Set_Depth(int job, bool on);
bool GpuVoxel_Job_Depth(int job);
bool GpuVoxel_Depth_Page(uint16_t * tex_idx, int * size);

// One render (all sections of one Draw_Voxel) placed with its top left at (x, y) in the job's
// source space. False: the job failed (no GPU copy of a section, no room).
bool GpuVoxel_Add_Component(int job, VoxelGpuRender const & render, int x, int y);

// The job's image in its source space (union of its components, clipped).
bool GpuVoxel_Job_Image(int job, Rect & image);

// gpusprite.cpp: frame start, bake (places the images), place of a job's image on the page
// (false: not drawn this frame), submit (the compute passes, in the given view, before its draws).
void GpuVoxel_Begin_Frame(void);
void GpuVoxel_Bake(void);
bool GpuVoxel_Job_Place(int job, int & page_x, int & page_y);

/*
 * Smooth vehicles (Options.VoxelSupersample, docs/gpu_voxels.md section 11): with the option on in the
 * Modern HD look, each job is also drawn at Hi_Page's scale (voxel splat and pinhole fill grown with it)
 * onto a page of its own, in the voxel page's encoding. The 1x image stays exactly as it was and keeps
 * coverage, depth, normals and every other reader; the sprite pass only takes each pixel's colour as the
 * mean of the drawn texels in its block. Job_Hi: where the job's source point (0, 0) lies on that page
 * (false: this job has no larger image this frame).
 */
bool GpuVoxel_Job_Hi(int job, int & hi_x, int & hi_y, int & scale);
bool GpuVoxel_Hi_Page(uint16_t * tex_idx, int * width, int * height, int * scale);
void GpuVoxel_Submit(uint16_t view);
void GpuVoxel_Shutdown(void);
void GpuVoxel_Log(void);
