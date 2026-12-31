/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// 3D Anti-Aliasing & Filtering Suite (SMAA 1x + FXAA 3.11 + FidelityFX CAS +
// World SSAA scaling + 16x Anisotropic Filtering with Soft/Sharp/Crisp mip-bias tiers).
//
// Pure presentation-only header: zero engine, bgfx, RNG, or simulation dependencies.
// Never reaches simulation state, CRC, network sync, or savegames.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace AA3D {

enum class AntiAliasMode : int
{
	Off  = 0,
	FXAA = 1,
	SMAA = 2,
	Count = 3
};

enum class AnisoMode : int
{
	Off = 0,
	X4  = 1,
	X8  = 2,
	X16 = 3,
	Count = 4
};

enum class WorldSsaaMode : int
{
	Auto = 0,
	X1   = 1,
	X2   = 2,
	Count = 3
};

// Pixels per map pixel of the scene passes over the zoomed battlefield (sceneview.h): Full as many as the world target, Map one.
enum class SceneDensity : int
{
	Map  = 0,
	Full = 1,
	Count = 2
};

inline constexpr AntiAliasMode DEFAULT_AA_MODE         = AntiAliasMode::SMAA;
inline constexpr AnisoMode     DEFAULT_ANISO_MODE      = AnisoMode::X16;
inline constexpr WorldSsaaMode DEFAULT_WORLD_SSAA_MODE = WorldSsaaMode::Auto;
inline constexpr SceneDensity  DEFAULT_SCENE_DENSITY   = SceneDensity::Full;

inline constexpr int SHARPEN_MIN        = 0;
inline constexpr int SHARPEN_MAX        = 100;
inline constexpr int SHARPEN_STEP       = 10;
inline constexpr int DEFAULT_SHARPEN_3D = 0;

// Safety cap on world RT pixel count (color BGRA8 + depth D32F + geom RGBA8 + light R32F = ~20 B/px).
// Allows 4K x 2x SSAA (7680x4320 = 33.18M px, ~664 MB), while clamping 8K x 2x (15360x8640 = 132.7M px, ~2.65 GB) to 1x.
inline constexpr int64_t MAX_WORLD_RT_PIXELS = 36000000LL;

// Mip-bias clamp bounds for 3D meshes to keep detail crisp without shimmering.
inline constexpr float MESH_MIP_BIAS_MIN = -0.85f;
inline constexpr float MESH_MIP_BIAS_MAX =  0.50f;

// Plain local presentation settings kept outside OptionsClass (init.cpp writes
// OptionsClass raw into RECORD.BIN). Never reaches simulation, CRC, sync, or saves.
struct Settings
{
	int AntiAliasMode = static_cast<int>(DEFAULT_AA_MODE);
	int AnisoMode     = static_cast<int>(DEFAULT_ANISO_MODE);
	int WorldSsaaMode = static_cast<int>(DEFAULT_WORLD_SSAA_MODE);
	int Sharpen3D     = DEFAULT_SHARPEN_3D;
	int SceneDensity  = static_cast<int>(DEFAULT_SCENE_DENSITY);
};

static_assert(std::is_trivially_copyable_v<Settings>, "AA3D::Settings must stay plain data");

namespace Detail {

inline constexpr bool Is_Ascii_Space(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

inline void Trim_Range(char const * s, char const * & out_begin, char const * & out_end)
{
	if (s == nullptr) {
		out_begin = nullptr;
		out_end = nullptr;
		return;
	}
	char const * b = s;
	while (*b != '\0' && Is_Ascii_Space(*b)) {
		++b;
	}
	char const * e = b;
	while (*e != '\0') {
		++e;
	}
	while (e > b && Is_Ascii_Space(*(e - 1))) {
		--e;
	}
	out_begin = b;
	out_end = e;
}

inline bool Ascii_Iequals_Range(char const * begin, char const * end, char const * lit)
{
	if (begin == nullptr || end == nullptr || lit == nullptr) {
		return false;
	}
	char const * p = begin;
	while (p < end && *lit != '\0') {
		unsigned char const ca = static_cast<unsigned char>(*p);
		unsigned char const cb = static_cast<unsigned char>(*lit);
		unsigned char const la = (ca >= 'A' && ca <= 'Z') ? static_cast<unsigned char>(ca + ('a' - 'A')) : ca;
		unsigned char const lb = (cb >= 'A' && cb <= 'Z') ? static_cast<unsigned char>(cb + ('a' - 'A')) : cb;
		if (la != lb) {
			return false;
		}
		++p;
		++lit;
	}
	return p == end && *lit == '\0';
}

inline bool Parse_Int_Strict_Range(char const * begin, char const * end, int & out_value)
{
	if (begin == nullptr || end == nullptr || begin >= end) {
		return false;
	}
	char const * p = begin;
	bool neg = false;
	if (*p == '-') {
		neg = true;
		++p;
	} else if (*p == '+') {
		++p;
	}
	if (p >= end || *p < '0' || *p > '9') {
		return false;
	}
	int64_t acc = 0;
	while (p < end && *p >= '0' && *p <= '9') {
		acc = acc * 10 + (*p - '0');
		if (acc > 1000000LL) {
			return false;
		}
		++p;
	}
	if (p != end) {
		return false;
	}
	out_value = static_cast<int>(neg ? -acc : acc);
	return true;
}

inline bool Parse_Int_Strict(char const * s, int & out_value)
{
	char const * begin = nullptr;
	char const * end = nullptr;
	Trim_Range(s, begin, end);
	return Parse_Int_Strict_Range(begin, end, out_value);
}

} // namespace Detail

// --- AntiAliasMode ---

inline constexpr AntiAliasMode Clamp_AntiAlias(int value)
{
	if (value <= static_cast<int>(AntiAliasMode::Off))  return AntiAliasMode::Off;
	if (value >= static_cast<int>(AntiAliasMode::SMAA)) return AntiAliasMode::SMAA;
	return static_cast<AntiAliasMode>(value);
}

inline constexpr int Next_AntiAlias(int current, int direction)
{
	int const count = static_cast<int>(AntiAliasMode::Count);
	int const cur = static_cast<int>(Clamp_AntiAlias(current));
	int const step = (direction < 0) ? -1 : 1;
	return ((cur + step) % count + count) % count;
}

inline constexpr char const * Format_AntiAlias(AntiAliasMode mode)
{
	switch (mode) {
		case AntiAliasMode::Off:  return "Off";
		case AntiAliasMode::FXAA: return "FXAA";
		case AntiAliasMode::SMAA: return "SMAA";
		default:                  return "SMAA";
	}
}

inline constexpr char const * AntiAlias_Label(int mode)
{
	switch (Clamp_AntiAlias(mode)) {
		case AntiAliasMode::Off:  return "Off";
		case AntiAliasMode::FXAA: return "FXAA 3.11";
		case AntiAliasMode::SMAA: return "SMAA 1x";
		default:                  return "SMAA 1x";
	}
}

inline AntiAliasMode Parse_AntiAlias(char const * text, AntiAliasMode fallback = DEFAULT_AA_MODE)
{
	char const * begin = nullptr;
	char const * end = nullptr;
	Detail::Trim_Range(text, begin, end);
	if (begin == nullptr || begin >= end) {
		return fallback;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "Off")
		|| Detail::Ascii_Iequals_Range(begin, end, "None")
		|| Detail::Ascii_Iequals_Range(begin, end, "Disabled")) {
		return AntiAliasMode::Off;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "FXAA")
		|| Detail::Ascii_Iequals_Range(begin, end, "FXAA3")
		|| Detail::Ascii_Iequals_Range(begin, end, "FXAA 3.11")) {
		return AntiAliasMode::FXAA;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "SMAA")
		|| Detail::Ascii_Iequals_Range(begin, end, "SMAA1x")
		|| Detail::Ascii_Iequals_Range(begin, end, "SMAA 1x")) {
		return AntiAliasMode::SMAA;
	}
	int numeric = 0;
	if (Detail::Parse_Int_Strict_Range(begin, end, numeric)) {
		if (numeric >= 0 && numeric < static_cast<int>(AntiAliasMode::Count)) {
			return static_cast<AntiAliasMode>(numeric);
		}
	}
	return fallback;
}

// --- AnisoMode ---
// bgfx exposes a binary hardware anisotropy switch (BGFX_RESET_MAXANISOTROPY: 1x isotropic vs
// 16x hardware max) rather than a per-sampler numeric anisotropy cap. The three enabled tiers
// honestly expose 16x hardware anisotropy paired with graded mip-bias sharpness:
//   Off       (0):  1x isotropic, mesh mip-bias  0.00, terrain mip-bias  0.00
//   16x Soft  (1): 16x hardware,  mesh mip-bias -0.15, terrain mip-bias -0.12
//   16x Sharp (2): 16x hardware,  mesh mip-bias -0.30, terrain mip-bias -0.25
//   16x Crisp (3): 16x hardware,  mesh mip-bias -0.45, terrain mip-bias -0.40

inline constexpr AnisoMode Clamp_Aniso(int value)
{
	if (value <= static_cast<int>(AnisoMode::Off)) return AnisoMode::Off;
	if (value >= static_cast<int>(AnisoMode::X16)) return AnisoMode::X16;
	return static_cast<AnisoMode>(value);
}

inline constexpr int Next_Aniso(int current, int direction)
{
	int const count = static_cast<int>(AnisoMode::Count);
	int const cur = static_cast<int>(Clamp_Aniso(current));
	int const step = (direction < 0) ? -1 : 1;
	return ((cur + step) % count + count) % count;
}

inline constexpr char const * Format_Aniso(AnisoMode mode)
{
	switch (mode) {
		case AnisoMode::Off: return "Off";
		case AnisoMode::X4:  return "16x Soft";
		case AnisoMode::X8:  return "16x Sharp";
		case AnisoMode::X16: return "16x Crisp";
		default:             return "16x Crisp";
	}
}

inline constexpr char const * Aniso_Label(int mode)
{
	return Format_Aniso(Clamp_Aniso(mode));
}

inline AnisoMode Parse_Aniso(char const * text, AnisoMode fallback = DEFAULT_ANISO_MODE)
{
	char const * begin = nullptr;
	char const * end = nullptr;
	Detail::Trim_Range(text, begin, end);
	if (begin == nullptr || begin >= end) {
		return fallback;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "Off")
		|| Detail::Ascii_Iequals_Range(begin, end, "None")
		|| Detail::Ascii_Iequals_Range(begin, end, "1x")) {
		return AnisoMode::Off;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "16x Soft")
		|| Detail::Ascii_Iequals_Range(begin, end, "Soft")
		|| Detail::Ascii_Iequals_Range(begin, end, "4x")) {
		return AnisoMode::X4;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "16x Sharp")
		|| Detail::Ascii_Iequals_Range(begin, end, "Sharp")
		|| Detail::Ascii_Iequals_Range(begin, end, "8x")) {
		return AnisoMode::X8;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "16x Crisp")
		|| Detail::Ascii_Iequals_Range(begin, end, "Crisp")
		|| Detail::Ascii_Iequals_Range(begin, end, "16x")) {
		return AnisoMode::X16;
	}
	int numeric = 0;
	if (Detail::Parse_Int_Strict_Range(begin, end, numeric)) {
		switch (numeric) {
			case 0:  return AnisoMode::Off;
			case 1:
			case 4:  return AnisoMode::X4;
			case 2:
			case 8:  return AnisoMode::X8;
			case 3:
			case 16: return AnisoMode::X16;
			default: return fallback;
		}
	}
	return fallback;
}

// Effective hardware anisotropy ratio requested from bgfx: 1 (Off) or 16 (enabled tiers).
inline constexpr int Effective_Anisotropy(AnisoMode mode)
{
	return (mode == AnisoMode::Off) ? 1 : 16;
}

// bgfx exposes global BGFX_RESET_MAXANISOTROPY + per-sampler BGFX_SAMPLER_{MIN,MAG}_ANISOTROPIC
// (no per-sampler numeric MaxAnisotropy API). Enable hardware 16x anisotropic filtering for
// Soft/Sharp/Crisp tiers and pair with graded monotonic mip-bias (0.0 / -0.15 / -0.30 / -0.45).
inline constexpr bool Hardware_Aniso_Enabled(AnisoMode mode)
{
	return mode != AnisoMode::Off;
}

// Monotonically sharper (more negative) mip-bias for 3D meshes across tiers:
// Off = 0.00, 16x Soft = -0.15, 16x Sharp = -0.30, 16x Crisp = -0.45.
inline constexpr float Mesh_Mip_Bias(AnisoMode mode)
{
	switch (mode) {
		case AnisoMode::Off: return  0.00f;
		case AnisoMode::X4:  return -0.15f;
		case AnisoMode::X8:  return -0.30f;
		case AnisoMode::X16: return -0.45f;
		default:             return -0.45f;
	}
}

inline constexpr float Combine_Mesh_Mip_Bias(float base_bias, AnisoMode mode)
{
	return std::clamp(base_bias + Mesh_Mip_Bias(mode), MESH_MIP_BIAS_MIN, MESH_MIP_BIAS_MAX);
}

// Monotonically sharper mip-bias delta for HD terrain sheets/tiles (passed separately in
// SHEET_LOOK(11).w so unbiased u_hdParams.z stays intact for the < 1.15 relief gate):
// Off = 0.00, 16x Soft = -0.12, 16x Sharp = -0.25, 16x Crisp = -0.40.
inline constexpr float Terrain_Mip_Bias(AnisoMode mode)
{
	switch (mode) {
		case AnisoMode::Off: return  0.00f;
		case AnisoMode::X4:  return -0.12f;
		case AnisoMode::X8:  return -0.25f;
		case AnisoMode::X16: return -0.40f;
		default:             return -0.40f;
	}
}

inline constexpr float Apply_Terrain_Mip_Bias(float base_mip, AnisoMode mode)
{
	return std::max(0.0f, base_mip + Terrain_Mip_Bias(mode));
}

// --- WorldSsaaMode ---

inline constexpr WorldSsaaMode Clamp_WorldSsaa(int value)
{
	if (value <= static_cast<int>(WorldSsaaMode::Auto)) return WorldSsaaMode::Auto;
	if (value >= static_cast<int>(WorldSsaaMode::X2))   return WorldSsaaMode::X2;
	return static_cast<WorldSsaaMode>(value);
}

inline constexpr int Next_WorldSsaa(int current, int direction)
{
	int const count = static_cast<int>(WorldSsaaMode::Count);
	int const cur = static_cast<int>(Clamp_WorldSsaa(current));
	int const step = (direction < 0) ? -1 : 1;
	return ((cur + step) % count + count) % count;
}

inline constexpr char const * Format_WorldSsaa(WorldSsaaMode mode)
{
	switch (mode) {
		case WorldSsaaMode::Auto: return "Auto";
		case WorldSsaaMode::X1:   return "1x";
		case WorldSsaaMode::X2:   return "2x";
		default:                  return "Auto";
	}
}

inline constexpr char const * WorldSsaa_Label(int mode)
{
	return Format_WorldSsaa(Clamp_WorldSsaa(mode));
}

inline WorldSsaaMode Parse_WorldSsaa(char const * text, WorldSsaaMode fallback = DEFAULT_WORLD_SSAA_MODE)
{
	char const * begin = nullptr;
	char const * end = nullptr;
	Detail::Trim_Range(text, begin, end);
	if (begin == nullptr || begin >= end) {
		return fallback;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "Auto")) {
		return WorldSsaaMode::Auto;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "1x")
		|| Detail::Ascii_Iequals_Range(begin, end, "Off")
		|| Detail::Ascii_Iequals_Range(begin, end, "Native")) {
		return WorldSsaaMode::X1;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "2x")) {
		return WorldSsaaMode::X2;
	}
	int numeric = 0;
	if (Detail::Parse_Int_Strict_Range(begin, end, numeric)) {
		if (numeric >= 0 && numeric < static_cast<int>(WorldSsaaMode::Count)) {
			return static_cast<WorldSsaaMode>(numeric);
		}
	}
	return fallback;
}

inline constexpr int Auto_World_Supersample(float camera_zoom)
{
	return camera_zoom > 3.001f ? 4 : (camera_zoom > 2.001f ? 3 : (camera_zoom > 1.001f ? 2 : 1));
}

// Resolves effective world supersample factor safely clamped against GPU maxTextureSize,
// optional width budget (e.g. eased-zoom screen width cap), and MAX_WORLD_RT_PIXELS OOM cap.
inline constexpr int Resolve_World_Supersample(
	WorldSsaaMode mode,
	float camera_zoom,
	int tact_w,
	int tact_h,
	int max_tex_size,
	int max_width_budget = 0)
{
	if (tact_w <= 0 || tact_h <= 0 || max_tex_size <= 0) {
		return 1;
	}
	int const auto_ss = Auto_World_Supersample(camera_zoom);
	int ss = 1;
	switch (mode) {
		case WorldSsaaMode::X1:
			ss = 1;
			break;
		case WorldSsaaMode::X2:
			ss = std::max(2, auto_ss);
			break;
		case WorldSsaaMode::Auto:
		default:
			ss = auto_ss;
			break;
	}
	int const width_cap = (max_width_budget > 0) ? std::min(max_tex_size, max_width_budget) : max_tex_size;
	while (ss > 1) {
		int64_t const rt_w = static_cast<int64_t>(tact_w) * static_cast<int64_t>(ss);
		int64_t const rt_h = static_cast<int64_t>(tact_h) * static_cast<int64_t>(ss);
		if (rt_w <= static_cast<int64_t>(width_cap)
			&& rt_h <= static_cast<int64_t>(max_tex_size)
			&& (rt_w * rt_h) <= MAX_WORLD_RT_PIXELS) {
			break;
		}
		--ss;
	}
	return std::max(ss, 1);
}

// --- SceneDensity ---

inline constexpr SceneDensity Clamp_SceneDensity(int value)
{
	return (value <= static_cast<int>(SceneDensity::Map)) ? SceneDensity::Map : SceneDensity::Full;
}

inline constexpr char const * Format_SceneDensity(SceneDensity mode)
{
	return (mode == SceneDensity::Map) ? "Map" : "Full";
}

inline SceneDensity Parse_SceneDensity(char const * text, SceneDensity fallback = DEFAULT_SCENE_DENSITY)
{
	char const * begin = nullptr;
	char const * end = nullptr;
	Detail::Trim_Range(text, begin, end);
	if (begin == nullptr || begin >= end) {
		return fallback;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "Full")) {
		return SceneDensity::Full;
	}
	if (Detail::Ascii_Iequals_Range(begin, end, "Map")) {
		return SceneDensity::Map;
	}
	return fallback;
}

// --- Sharpen3D (FidelityFX CAS, 0..100 step 10) ---

inline constexpr int Clamp_Sharpen(int value)
{
	int const clamped = std::clamp(value, SHARPEN_MIN, SHARPEN_MAX);
	return ((clamped + SHARPEN_STEP / 2) / SHARPEN_STEP) * SHARPEN_STEP;
}

inline constexpr int Step_Sharpen(int current, int direction)
{
	int const base = Clamp_Sharpen(current);
	int const step = (direction < 0) ? -SHARPEN_STEP : (direction > 0 ? SHARPEN_STEP : 0);
	return Clamp_Sharpen(base + step);
}

inline constexpr float Sharpen_Fraction(int value)
{
	return static_cast<float>(Clamp_Sharpen(value)) / static_cast<float>(SHARPEN_MAX);
}

inline int Parse_Sharpen(char const * text, int fallback = DEFAULT_SHARPEN_3D)
{
	int numeric = 0;
	if (!Detail::Parse_Int_Strict(text, numeric)) {
		return Clamp_Sharpen(fallback);
	}
	return Clamp_Sharpen(numeric);
}

inline int Parse_Sharpen3D(char const * text, int fallback = DEFAULT_SHARPEN_3D)
{
	return Parse_Sharpen(text, fallback);
}

inline constexpr bool Post_Pass_Active(AntiAliasMode mode, int sharpen_3d)
{
	return mode != AntiAliasMode::Off || Clamp_Sharpen(sharpen_3d) > 0;
}

// Pure scalar mirror of fs_aa_smaa_blend.sc smaaArea():
// Analytic subpixel coverage area on one side of a stair-step edge segment of length (d0 + d1 + 1).
// near0/near1: crossing edges pointing toward the side we are blending FROM (toward the neighbor).
// far0/far1:   crossing edges pointing toward the opposite side.
inline constexpr float Smaa_Area(float d0, float d1, bool near0, bool far0, bool near1, bool far1)
{
	// Any T-junction at either endpoint cancels crossing contribution so sharp corners stay crisp.
	if ((near0 && far0) || (near1 && far1)) {
		return 0.0f;
	}

	bool const c0_near = near0;
	bool const c0_far  = far0;
	bool const c1_near = near1;
	bool const c1_far  = far1;

	float const span_len = d0 + d1 + 1.0f;
	float const pos0 = d0 + 0.5f;
	float const pos1 = d1 + 0.5f;

	if (c0_near && c1_far) {
		// Z-shape sloping away from endpoint 0 toward endpoint 1.
		// Single-pixel 45-degree staircase (d0 == 0 && d1 == 0, spanLen == 1) sits on the
		// diagonal crossing where (0.5 - pos0/spanLen) collapses to 0; return 0.25 coverage.
		if (span_len < 1.5f) {
			return 0.25f;
		}
		return std::clamp(0.5f - pos0 / span_len, 0.0f, 0.5f);
	}
	if (c0_far && c1_near) {
		// Z-shape sloping away from endpoint 1 toward endpoint 0.
		if (span_len < 1.5f) {
			return 0.25f;
		}
		return std::clamp(0.5f - pos1 / span_len, 0.0f, 0.5f);
	}
	if (c0_near && c1_near) {
		// U-shape open toward the neighbor side.
		return std::clamp(0.5f - std::min(pos0, pos1) / span_len, 0.0f, 0.5f);
	}
	if (c0_near && !c1_near && !c1_far) {
		// Single-ended L-shape at endpoint 0.
		return std::clamp(0.5f * (1.0f - pos0 / span_len), 0.0f, 0.5f);
	}
	if (c1_near && !c0_near && !c0_far) {
		// Single-ended L-shape at endpoint 1.
		return std::clamp(0.5f * (1.0f - pos1 / span_len), 0.0f, 0.5f);
	}
	return 0.0f;
}

} // namespace AA3D
