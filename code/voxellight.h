/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>

namespace VoxelLight {

// Matches the truncated pi used by DefaultLightAngle in _voxel.cpp.
inline constexpr double TRUNC_PI = 3.1415;

inline constexpr float DEFAULT_AZIMUTH_DEG = 0.0f;
inline constexpr float DEFAULT_ELEVATION_DEG = 45.0f;
inline constexpr float DEFAULT_SHADOW_OFFSET = 6.0f;
inline constexpr float MAX_ABS_SHADOW_OFFSET = 64.0f;

struct Params {
	float AzimuthDeg = DEFAULT_AZIMUTH_DEG;
	float ElevationDeg = DEFAULT_ELEVATION_DEG;
	float ShadowOffset = DEFAULT_SHADOW_OFFSET;
};

struct Vec3 {
	float X = 0.0f;
	float Y = 0.0f;
	float Z = 0.0f;
};

struct Computed {
	float ElevationRad = 0.0f;
	Vec3 LightSource{};
	Vec3 ShadowVector{};
};

inline float Deg_To_Rad(float deg) noexcept
{
	return static_cast<float>(static_cast<double>(deg) * (TRUNC_PI / 180.0));
}

inline float Sanitize_Angle(float value, float fallback) noexcept
{
	return std::isfinite(value) ? value : fallback;
}

inline float Sanitize_Shadow_Offset(float value, float fallback) noexcept
{
	return std::isfinite(value) ? std::clamp(value, -MAX_ABS_SHADOW_OFFSET, MAX_ABS_SHADOW_OFFSET) : fallback;
}

inline bool Params_Differ(Params const & a, Params const & b) noexcept
{
	return a.AzimuthDeg != b.AzimuthDeg
		|| a.ElevationDeg != b.ElevationDeg
		|| a.ShadowOffset != b.ShadowOffset;
}

inline Computed Compute(Params const & p) noexcept
{
	float const az = Deg_To_Rad(p.AzimuthDeg);
	float const el = Deg_To_Rad(p.ElevationDeg);
	float const ca = std::cos(az);
	float const sa = std::sin(az);
	float const ce = std::cos(el);
	float const se = std::sin(el);
	float const lx = -ca * ce;
	float const ly = (p.AzimuthDeg == 0.0f) ? 0.0f : (-sa * ce);
	float const lz = se;
	float const sx = (p.ShadowOffset == 0.0f || lx == 0.0f) ? 0.0f : (-p.ShadowOffset * lx);
	float const sy = (p.ShadowOffset == 0.0f || ly == 0.0f) ? 0.0f : (-p.ShadowOffset * ly);
	return Computed{el, Vec3{lx, ly, lz}, Vec3{sx, sy, 0.0f}};
}

}
