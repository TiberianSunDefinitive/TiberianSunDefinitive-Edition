/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "aa3d.h"
#include "autodetail.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <type_traits>

namespace {

int g_failures = 0;

void Check(bool cond, char const * expr, int line)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++g_failures;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

void Test_Defaults(void)
{
	CHECK(AA3D::DEFAULT_AA_MODE == AA3D::AntiAliasMode::SMAA);
	CHECK(AA3D::DEFAULT_ANISO_MODE == AA3D::AnisoMode::X16);
	CHECK(AA3D::DEFAULT_WORLD_SSAA_MODE == AA3D::WorldSsaaMode::Auto);
	CHECK(AA3D::DEFAULT_SHARPEN_3D == 0);
	CHECK(AA3D::SHARPEN_MIN == 0);
	CHECK(AA3D::SHARPEN_MAX == 100);
	CHECK(AA3D::SHARPEN_STEP == 10);

	// AA3D::Settings stays plain data outside OptionsClass (RECORD.BIN compatibility).
	static_assert(std::is_trivially_copyable_v<AA3D::Settings>);
	AA3D::Settings defaults;
	CHECK(defaults.AntiAliasMode == static_cast<int>(AA3D::DEFAULT_AA_MODE));
	CHECK(defaults.AnisoMode == static_cast<int>(AA3D::DEFAULT_ANISO_MODE));
	CHECK(defaults.WorldSsaaMode == static_cast<int>(AA3D::DEFAULT_WORLD_SSAA_MODE));
	CHECK(defaults.Sharpen3D == AA3D::DEFAULT_SHARPEN_3D);
}

void Test_AntiAlias_Ini_And_Cycling(void)
{
	// Round-trip every valid enum value through Format -> Parse.
	for (int i = 0; i < static_cast<int>(AA3D::AntiAliasMode::Count); ++i) {
		auto const mode = static_cast<AA3D::AntiAliasMode>(i);
		char const * const formatted = AA3D::Format_AntiAlias(mode);
		CHECK(AA3D::Parse_AntiAlias(formatted, AA3D::AntiAliasMode::Off) == mode);
		CHECK(AA3D::Clamp_AntiAlias(i) == mode);
	}

	// Numeric & case-insensitive string parsing (including leading & trailing ASCII whitespace).
	CHECK(AA3D::Parse_AntiAlias("0") == AA3D::AntiAliasMode::Off);
	CHECK(AA3D::Parse_AntiAlias("1") == AA3D::AntiAliasMode::FXAA);
	CHECK(AA3D::Parse_AntiAlias("2") == AA3D::AntiAliasMode::SMAA);
	CHECK(AA3D::Parse_AntiAlias("off") == AA3D::AntiAliasMode::Off);
	CHECK(AA3D::Parse_AntiAlias("  fxaa ") == AA3D::AntiAliasMode::FXAA);
	CHECK(AA3D::Parse_AntiAlias("\tfxaa\r\n") == AA3D::AntiAliasMode::FXAA);
	CHECK(AA3D::Parse_AntiAlias("\vFXAA\f") == AA3D::AntiAliasMode::FXAA);
	CHECK(AA3D::Parse_AntiAlias("FXAA 3.11") == AA3D::AntiAliasMode::FXAA);
	CHECK(AA3D::Parse_AntiAlias("smaa") == AA3D::AntiAliasMode::SMAA);
	CHECK(AA3D::Parse_AntiAlias("  SMAA 1x \t") == AA3D::AntiAliasMode::SMAA);

	// Invalid / out-of-range fallback.
	CHECK(AA3D::Parse_AntiAlias(nullptr, AA3D::AntiAliasMode::SMAA) == AA3D::AntiAliasMode::SMAA);
	CHECK(AA3D::Parse_AntiAlias("", AA3D::AntiAliasMode::FXAA) == AA3D::AntiAliasMode::FXAA);
	CHECK(AA3D::Parse_AntiAlias("MSAA", AA3D::AntiAliasMode::SMAA) == AA3D::AntiAliasMode::SMAA);
	CHECK(AA3D::Parse_AntiAlias("-1", AA3D::AntiAliasMode::SMAA) == AA3D::AntiAliasMode::SMAA);
	CHECK(AA3D::Parse_AntiAlias("99", AA3D::AntiAliasMode::FXAA) == AA3D::AntiAliasMode::FXAA);
	CHECK(AA3D::Clamp_AntiAlias(-10) == AA3D::AntiAliasMode::Off);
	CHECK(AA3D::Clamp_AntiAlias(99) == AA3D::AntiAliasMode::SMAA);

	// Cycling wraps cleanly in both directions.
	CHECK(AA3D::Next_AntiAlias(0, +1) == 1);
	CHECK(AA3D::Next_AntiAlias(1, +1) == 2);
	CHECK(AA3D::Next_AntiAlias(2, +1) == 0);
	CHECK(AA3D::Next_AntiAlias(0, -1) == 2);
	CHECK(AA3D::Next_AntiAlias(2, -1) == 1);
	CHECK(std::strcmp(AA3D::AntiAlias_Label(0), "Off") == 0);
	CHECK(std::strcmp(AA3D::AntiAlias_Label(1), "FXAA 3.11") == 0);
	CHECK(std::strcmp(AA3D::AntiAlias_Label(2), "SMAA 1x") == 0);
}

void Test_Aniso_Ini_Values_And_MipBias(void)
{
	// Round-trip every valid enum value through Format -> Parse.
	for (int i = 0; i < static_cast<int>(AA3D::AnisoMode::Count); ++i) {
		auto const mode = static_cast<AA3D::AnisoMode>(i);
		char const * const formatted = AA3D::Format_Aniso(mode);
		CHECK(AA3D::Parse_Aniso(formatted, AA3D::AnisoMode::Off) == mode);
		CHECK(AA3D::Clamp_Aniso(i) == mode);
	}

	// Honest bgfx anisotropy labels: Off, 16x Soft, 16x Sharp, 16x Crisp.
	CHECK(std::strcmp(AA3D::Aniso_Label(0), "Off") == 0);
	CHECK(std::strcmp(AA3D::Aniso_Label(1), "16x Soft") == 0);
	CHECK(std::strcmp(AA3D::Aniso_Label(2), "16x Sharp") == 0);
	CHECK(std::strcmp(AA3D::Aniso_Label(3), "16x Crisp") == 0);

	// Honest tier names (with whitespace), legacy 4x/8x/16x INI strings, and numeric forms.
	CHECK(AA3D::Parse_Aniso("0") == AA3D::AnisoMode::Off);
	CHECK(AA3D::Parse_Aniso("1") == AA3D::AnisoMode::X4);
	CHECK(AA3D::Parse_Aniso("2") == AA3D::AnisoMode::X8);
	CHECK(AA3D::Parse_Aniso("3") == AA3D::AnisoMode::X16);
	CHECK(AA3D::Parse_Aniso("4") == AA3D::AnisoMode::X4);
	CHECK(AA3D::Parse_Aniso("8") == AA3D::AnisoMode::X8);
	CHECK(AA3D::Parse_Aniso("16") == AA3D::AnisoMode::X16);
	CHECK(AA3D::Parse_Aniso("  4X \t") == AA3D::AnisoMode::X4);
	CHECK(AA3D::Parse_Aniso("8X") == AA3D::AnisoMode::X8);
	CHECK(AA3D::Parse_Aniso("16X") == AA3D::AnisoMode::X16);
	CHECK(AA3D::Parse_Aniso("  16x soft \r\n") == AA3D::AnisoMode::X4);
	CHECK(AA3D::Parse_Aniso("\v16x Sharp\f") == AA3D::AnisoMode::X8);
	CHECK(AA3D::Parse_Aniso("16x Sharp") == AA3D::AnisoMode::X8);
	CHECK(AA3D::Parse_Aniso("16x Crisp ") == AA3D::AnisoMode::X16);
	CHECK(AA3D::Parse_Aniso("1x") == AA3D::AnisoMode::Off);

	// Invalid / out-of-range fallback.
	CHECK(AA3D::Parse_Aniso(nullptr, AA3D::AnisoMode::X16) == AA3D::AnisoMode::X16);
	CHECK(AA3D::Parse_Aniso("32x", AA3D::AnisoMode::X8) == AA3D::AnisoMode::X8);
	CHECK(AA3D::Parse_Aniso("-4", AA3D::AnisoMode::X16) == AA3D::AnisoMode::X16);
	CHECK(AA3D::Parse_Aniso("2x", AA3D::AnisoMode::X4) == AA3D::AnisoMode::X4);

	// Honest effective hardware anisotropy: 1 (Off) or 16 (enabled tiers).
	CHECK(AA3D::Effective_Anisotropy(AA3D::AnisoMode::Off) == 1);
	CHECK(AA3D::Effective_Anisotropy(AA3D::AnisoMode::X4)  == 16);
	CHECK(AA3D::Effective_Anisotropy(AA3D::AnisoMode::X8)  == 16);
	CHECK(AA3D::Effective_Anisotropy(AA3D::AnisoMode::X16) == 16);
	CHECK(!AA3D::Hardware_Aniso_Enabled(AA3D::AnisoMode::Off));
	CHECK(AA3D::Hardware_Aniso_Enabled(AA3D::AnisoMode::X4));
	CHECK(AA3D::Hardware_Aniso_Enabled(AA3D::AnisoMode::X8));
	CHECK(AA3D::Hardware_Aniso_Enabled(AA3D::AnisoMode::X16));

	// Mip-bias strict monotonicity (0.0 / -0.15 / -0.30 / -0.45) and safe clamping.
	float const m0  = AA3D::Mesh_Mip_Bias(AA3D::AnisoMode::Off);
	float const m4  = AA3D::Mesh_Mip_Bias(AA3D::AnisoMode::X4);
	float const m8  = AA3D::Mesh_Mip_Bias(AA3D::AnisoMode::X8);
	float const m16 = AA3D::Mesh_Mip_Bias(AA3D::AnisoMode::X16);
	CHECK(std::fabs(m0 - 0.00f) < 1.0e-6f);
	CHECK(std::fabs(m4 - (-0.15f)) < 1.0e-6f);
	CHECK(std::fabs(m8 - (-0.30f)) < 1.0e-6f);
	CHECK(std::fabs(m16 - (-0.45f)) < 1.0e-6f);
	CHECK(m0 > m4);
	CHECK(m4 > m8);
	CHECK(m8 > m16);
	CHECK(m16 >= AA3D::MESH_MIP_BIAS_MIN);
	CHECK(AA3D::Combine_Mesh_Mip_Bias(-0.5f, AA3D::AnisoMode::X16) >= AA3D::MESH_MIP_BIAS_MIN);
	CHECK(AA3D::Combine_Mesh_Mip_Bias(-0.5f, AA3D::AnisoMode::X16) <= -0.5f);

	float const t0  = AA3D::Terrain_Mip_Bias(AA3D::AnisoMode::Off);
	float const t4  = AA3D::Terrain_Mip_Bias(AA3D::AnisoMode::X4);
	float const t8  = AA3D::Terrain_Mip_Bias(AA3D::AnisoMode::X8);
	float const t16 = AA3D::Terrain_Mip_Bias(AA3D::AnisoMode::X16);
	CHECK(t0 == 0.0f);
	CHECK(t0 > t4);
	CHECK(t4 > t8);
	CHECK(t8 > t16);
	CHECK(AA3D::Apply_Terrain_Mip_Bias(0.2f, AA3D::AnisoMode::X16) == 0.0f);
	CHECK(AA3D::Apply_Terrain_Mip_Bias(1.65f, AA3D::AnisoMode::X16) < AA3D::Apply_Terrain_Mip_Bias(1.65f, AA3D::AnisoMode::Off));

	// Cycling.
	CHECK(AA3D::Next_Aniso(0, +1) == 1);
	CHECK(AA3D::Next_Aniso(3, +1) == 0);
	CHECK(AA3D::Next_Aniso(0, -1) == 3);
}

void Test_WorldSsaa_Ini_And_Clamping(void)
{
	// Round-trip.
	for (int i = 0; i < static_cast<int>(AA3D::WorldSsaaMode::Count); ++i) {
		auto const mode = static_cast<AA3D::WorldSsaaMode>(i);
		char const * const formatted = AA3D::Format_WorldSsaa(mode);
		CHECK(AA3D::Parse_WorldSsaa(formatted, AA3D::WorldSsaaMode::X1) == mode);
	}
	CHECK(AA3D::Parse_WorldSsaa("0") == AA3D::WorldSsaaMode::Auto);
	CHECK(AA3D::Parse_WorldSsaa("1") == AA3D::WorldSsaaMode::X1);
	CHECK(AA3D::Parse_WorldSsaa("2") == AA3D::WorldSsaaMode::X2);
	CHECK(AA3D::Parse_WorldSsaa("  auto \t") == AA3D::WorldSsaaMode::Auto);
	CHECK(AA3D::Parse_WorldSsaa("1X ") == AA3D::WorldSsaaMode::X1);
	CHECK(AA3D::Parse_WorldSsaa(" 2X\r\n") == AA3D::WorldSsaaMode::X2);
	CHECK(AA3D::Parse_WorldSsaa("\v2x\f") == AA3D::WorldSsaaMode::X2);
	CHECK(AA3D::Parse_WorldSsaa("4x", AA3D::WorldSsaaMode::Auto) == AA3D::WorldSsaaMode::Auto);
	CHECK(AA3D::Parse_WorldSsaa(nullptr, AA3D::WorldSsaaMode::X2) == AA3D::WorldSsaaMode::X2);

	// 1080p (1920x1080) clamping against maxTextureSize.
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::Auto, 1.0f, 1920, 1080, 16384) == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::Auto, 2.0f, 1920, 1080, 16384) == 2);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X1,   2.0f, 1920, 1080, 16384) == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2,   1.0f, 1920, 1080, 16384) == 2);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2,   1.0f, 1920, 1080, 4096)  == 2); // 3840x2160 fits 4096
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2,   1.0f, 1920, 1080, 2048)  == 1); // 3840 > 2048 -> 1x

	// 4K (3840x2160) clamping against maxTextureSize.
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::Auto, 1.0f, 3840, 2160, 16384) == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X1,   1.0f, 3840, 2160, 16384) == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2,   1.0f, 3840, 2160, 16384) == 2); // 7680x4320 = 33.18M px <= 36M
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2,   1.0f, 3840, 2160, 8192)  == 2); // 7680x4320 fits 8192
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2,   1.0f, 3840, 2160, 4096)  == 1); // 7680 > 4096 -> 1x
	// 4K eased zoom at 4x must clamp down safely below 16384 & OOM cap.
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::Auto, 4.0f, 3840, 2160, 16384) == 2);

	// 8K (7680x4320): 2x would be 15360x8640 (~2.65 GB) -> clamped to 1x even at maxTextureSize = 16384!
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2,   1.0f, 7680, 4320, 16384) == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2,   1.0f, 7680, 4320, 8192)  == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::Auto, 2.0f, 7680, 4320, 16384) == 1);

	// Optional width budget & degenerate inputs.
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2, 1.0f, 1920, 1080, 16384, 3000) == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2, 1.0f, 0, 1080, 16384) == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2, 1.0f, 1920, -1, 16384) == 1);
	CHECK(AA3D::Resolve_World_Supersample(AA3D::WorldSsaaMode::X2, 1.0f, 1920, 1080, 0) == 1);

	// Cycling.
	CHECK(AA3D::Next_WorldSsaa(0, +1) == 1);
	CHECK(AA3D::Next_WorldSsaa(2, +1) == 0);
	CHECK(AA3D::Next_WorldSsaa(0, -1) == 2);
}

void Test_Sharpen3D_And_PostPassActive(void)
{
	CHECK(AA3D::Clamp_Sharpen(-50) == 0);
	CHECK(AA3D::Clamp_Sharpen(0)   == 0);
	CHECK(AA3D::Clamp_Sharpen(4)   == 0);
	CHECK(AA3D::Clamp_Sharpen(5)   == 10);
	CHECK(AA3D::Clamp_Sharpen(14)  == 10);
	CHECK(AA3D::Clamp_Sharpen(15)  == 20);
	CHECK(AA3D::Clamp_Sharpen(50)  == 50);
	CHECK(AA3D::Clamp_Sharpen(95)  == 100);
	CHECK(AA3D::Clamp_Sharpen(150) == 100);

	CHECK(AA3D::Step_Sharpen(0, -1)   == 0);
	CHECK(AA3D::Step_Sharpen(0, +1)   == 10);
	CHECK(AA3D::Step_Sharpen(90, +1)  == 100);
	CHECK(AA3D::Step_Sharpen(100, +1) == 100);
	CHECK(AA3D::Step_Sharpen(50, -1)  == 40);

	CHECK(std::fabs(AA3D::Sharpen_Fraction(0) - 0.0f) < 1.0e-6f);
	CHECK(std::fabs(AA3D::Sharpen_Fraction(50) - 0.5f) < 1.0e-6f);
	CHECK(std::fabs(AA3D::Sharpen_Fraction(100) - 1.0f) < 1.0e-6f);

	CHECK(AA3D::Parse_Sharpen("30") == 30);
	CHECK(AA3D::Parse_Sharpen("  30 \t\r\n") == 30);
	CHECK(AA3D::Parse_Sharpen("\v40\f") == 40);
	CHECK(AA3D::Parse_Sharpen("37") == 40);
	CHECK(AA3D::Parse_Sharpen("999") == 100);
	CHECK(AA3D::Parse_Sharpen("-5") == 0);
	CHECK(AA3D::Parse_Sharpen("bogus", 20) == 20);
	CHECK(AA3D::Parse_Sharpen3D("30abc", 20) == 20);
	CHECK(AA3D::Parse_Sharpen3D(" 60 ", 0) == 60);
	CHECK(AA3D::Parse_Sharpen3D("\f60\v", 0) == 60);

	// Post-pass runs when AA is enabled OR when Sharpen3D > 0 (even if AA is Off).
	CHECK(!AA3D::Post_Pass_Active(AA3D::AntiAliasMode::Off, 0));
	CHECK(AA3D::Post_Pass_Active(AA3D::AntiAliasMode::Off, 10));
	CHECK(AA3D::Post_Pass_Active(AA3D::AntiAliasMode::FXAA, 0));
	CHECK(AA3D::Post_Pass_Active(AA3D::AntiAliasMode::SMAA, 0));
	CHECK(AA3D::Post_Pass_Active(AA3D::AntiAliasMode::SMAA, 40));
}

void Test_Smaa_Area_Coverage(void)
{
	// 45-degree 1-pixel diagonal staircase (Z-pattern, d0 == 0 && d1 == 0, spanLen == 1):
	// both opposing crossing orientations must produce 0.25 coverage.
	float const diag_a = AA3D::Smaa_Area(0.0f, 0.0f, true, false, false, true);
	float const diag_b = AA3D::Smaa_Area(0.0f, 0.0f, false, true, true, false);
	CHECK(std::fabs(diag_a - 0.25f) < 1.0e-6f);
	CHECK(std::fabs(diag_b - 0.25f) < 1.0e-6f);
	CHECK(std::fabs(diag_a - diag_b) < 1.0e-6f);

	// Multi-pixel Z-shapes keep analytic ramp coverage.
	CHECK(std::fabs(AA3D::Smaa_Area(0.0f, 1.0f, true, false, false, true) - 0.25f) < 1.0e-6f);
	CHECK(std::fabs(AA3D::Smaa_Area(0.0f, 3.0f, true, false, false, true) - 0.375f) < 1.0e-6f);

	// Single-ended L-junctions smooth cleanly at both 1-pixel and multi-pixel spans.
	CHECK(std::fabs(AA3D::Smaa_Area(0.0f, 0.0f, true, false, false, false) - 0.25f) < 1.0e-6f);
	CHECK(std::fabs(AA3D::Smaa_Area(0.0f, 0.0f, false, false, true, false) - 0.25f) < 1.0e-6f);
	CHECK(std::fabs(AA3D::Smaa_Area(0.0f, 3.0f, true, false, false, false) - 0.4375f) < 1.0e-6f);

	// Flat uncrossed spans and T-junction cancellations must stay strictly 0.0.
	CHECK(AA3D::Smaa_Area(0.0f, 0.0f, false, false, false, false) == 0.0f);
	CHECK(AA3D::Smaa_Area(2.0f, 3.0f, false, false, false, false) == 0.0f);
	CHECK(AA3D::Smaa_Area(0.0f, 0.0f, true, true, false, true) == 0.0f);
	CHECK(AA3D::Smaa_Area(0.0f, 0.0f, false, true, false, true) == 0.0f);
	// T-junction at either endpoint paired with a near crossing at the opposite endpoint must cancel to 0.0.
	CHECK(AA3D::Smaa_Area(0.0f, 0.0f, true, true, true, false) == 0.0f);
	CHECK(AA3D::Smaa_Area(0.0f, 0.0f, true, false, true, true) == 0.0f);
	CHECK(AA3D::Smaa_Area(0.0f, 3.0f, true, true, true, false) == 0.0f);
	CHECK(AA3D::Smaa_Area(3.0f, 0.0f, true, false, true, true) == 0.0f);
}

// Pictures of 1/60 s whose graphics time is `ms`, for so many seconds; how often the detail changed.
int Run_Detail(AutoDetail & detail, int density, double ms, double seconds)
{
	int changes = 0;
	for (double at = 0.0; at < seconds; at += 1.0 / 60.0) {
		detail.Choose(density);
		changes += detail.Tick(1.0 / 60.0, ms, 0.0, true) ? 1 : 0;
	}
	return(changes);
}

void Test_Auto_Detail(void)
{
	AutoDetail away;
	Run_Detail(away, 2, 20.0, 3.0);
	Run_Detail(away, 4, 20.0, 1.5);
	Run_Detail(away, 4, 4.0, 9.0);
	CHECK(away.Density(2) == 1);
	Run_Detail(away, 4, 4.0, 3.0);
	away.Choose(2);
	CHECK(away.Density(2) == 2 && away.Is_Scene_Plain());

	AutoDetail detail;
	CHECK(Run_Detail(detail, 4, 8.0, 60.0) == 0);
	CHECK(Run_Detail(detail, 4, 20.0, 1.5) == 1);
	CHECK(detail.Is_Scene_Plain() && detail.Density(4) == 4);
	CHECK(Run_Detail(detail, 4, 20.0, 1.5) == 1);
	CHECK(detail.Density(4) == 2 && detail.Density(2) == 2);
	CHECK(Run_Detail(detail, 4, 20.0, 60.0) == 1);
	CHECK(detail.Density(4) == 1);
	CHECK(Run_Detail(detail, 4, 3.0, 9.0) == 0);
	CHECK(Run_Detail(detail, 4, 3.0, 60.0) == 3);
	CHECK(detail.Density(4) == 4 && !detail.Is_Scene_Plain());
	CHECK(Run_Detail(detail, 1, 40.0, 60.0) == 0);
	Run_Detail(detail, 4, 20.0, 60.0);
	detail.Choose(4, false);
	CHECK(detail.Density(4) == 4 && !detail.Is_Scene_Plain() && !detail.Tick(2.0, 20.0, 0.0, true));
}

} // namespace

int main(void)
{
	Test_Defaults();
	Test_AntiAlias_Ini_And_Cycling();
	Test_Aniso_Ini_Values_And_MipBias();
	Test_WorldSsaa_Ini_And_Clamping();
	Test_Sharpen3D_And_PostPassActive();
	Test_Smaa_Area_Coverage();
	Test_Auto_Detail();

	if (g_failures > 0) {
		std::fprintf(stderr, "AA3DTest: %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("AA3DTest: all checks passed\n");
	return 0;
}
