/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "_voxel.h"

#include "matrix3d.h"
#include "stbuffer.h"

bool UseVoxelCache;
Vector3 VoxelShadowLightVector;
float VoxelLightAngle;
Vector3 VoxelLightSource;
float VoxelCameraAngle;
Matrix3D VoxelCameraMatrix;
/*
 * The CPU voxel image cache is one arena that is flushed whole when it fills. Because 3D
 * vehicles are permanently enabled, stock vehicles and aircraft draw as 3D meshes rather than
 * CPU-rasterised voxels; a 512 KiB arena (~200-1,000 cached RLE images) stays as an emergency
 * fallback for custom mod voxels that lack a 3D mesh, reclaiming 23.5 MiB of static startup RAM.
 */
StaticBufferClass VoxelStaticBuffer(512 * 1024);

/// Both use the truncated pi the voxel code carries, not M_PI.
const float DefaultLightAngle = (float)(45 * (3.1415 / 180.0));
const float DefaultCameraAngle = (float)(55 * (3.1415 / 180.0));
