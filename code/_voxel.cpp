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
 * The voxel image cache is one arena that is flushed whole when it fills, after which every
 * on-screen voxel re-renders (a hitch). Westwood sized it at 2,000,000 bytes for 640x480,
 * where a few dozen voxel objects were visible. At 3840x2160 roughly 27x the map area is on
 * screen and the smooth-rotation cache holds 128 facings per pose instead of 32, so the arena
 * is 24 MiB (a cached image is ~0.5-2.5 KB RLE). Watch "voxcache" in the BENCH log: flushes
 * should stay at 0 in normal play.
 */
StaticBufferClass VoxelStaticBuffer(24 * 1024 * 1024);

/// Both use the truncated pi the voxel code carries, not M_PI.
const float DefaultLightAngle = (float)(45 * (3.1415 / 180.0));
const float DefaultCameraAngle = (float)(55 * (3.1415 / 180.0));
