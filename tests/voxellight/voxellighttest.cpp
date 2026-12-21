/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #463 (VoxelLightAzimuth, VoxelLightElevation, VoxelShadowOffset).

#include "voxellight.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Near(float a, float b, float eps = 1e-5f)
{
	return std::fabs(a - b) <= eps;
}

std::string Read_File(char const * relative_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + relative_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string Extract_Function_Body(std::string const & source, std::string const & signature)
{
	std::size_t const start = source.find(signature);
	if (start == std::string::npos) {
		return {};
	}
	std::size_t const open = source.find('{', start);
	if (open == std::string::npos) {
		return {};
	}
	int depth = 0;
	for (std::size_t i = open; i < source.size(); ++i) {
		if (source[i] == '{') {
			++depth;
		} else if (source[i] == '}') {
			--depth;
			if (depth == 0) {
				return source.substr(open, i - open + 1);
			}
		}
	}
	return {};
}

void Test_Default_Matches_Baseline(void)
{
	VoxelLight::Params const def{};
	VoxelLight::Computed const c = VoxelLight::Compute(def);
	float const expected_angle = static_cast<float>(45 * (3.1415 / 180.0));
	Check(c.ElevationRad == expected_angle, "default elevation matches _voxel.cpp DefaultLightAngle");
	Check(Near(c.LightSource.X, -std::cos(expected_angle))
		&& c.LightSource.Y == 0.0f && !std::signbit(c.LightSource.Y)
		&& Near(c.LightSource.Z, std::sin(expected_angle)),
		"default light source matches (-cos 45, +0, sin 45)");
	Check(Near(c.ShadowVector.X, 6.0f * std::cos(expected_angle))
		&& c.ShadowVector.Y == 0.0f && !std::signbit(c.ShadowVector.Y)
		&& c.ShadowVector.Z == 0.0f,
		"default shadow vector matches (6 * cos 45, +0, 0)");
}

void Test_Directional_Controls(void)
{
	// Azimuth 90 deg at elevation 0 deg points roughly along -Y.
	{
		VoxelLight::Computed const c = VoxelLight::Compute({90.0f, 0.0f, 6.0f});
		float const len = std::sqrt(c.LightSource.X * c.LightSource.X + c.LightSource.Y * c.LightSource.Y + c.LightSource.Z * c.LightSource.Z);
		Check(Near(len, 1.0f) && Near(c.LightSource.X, 0.0f, 1e-4f) && Near(c.LightSource.Y, -1.0f, 1e-4f) && Near(c.LightSource.Z, 0.0f, 1e-4f),
			"azimuth 90 / elevation 0 rotates light vector to unit -Y");
		Check(Near(c.ShadowVector.Y, 6.0f, 1e-3f) && Near(c.ShadowVector.X, 0.0f, 1e-3f),
			"shadow vector follows rotated azimuth");
	}

	// Azimuth 180 deg flips X sign.
	{
		VoxelLight::Computed const c = VoxelLight::Compute({180.0f, 45.0f, 6.0f});
		Check(c.LightSource.X > 0.7f && c.ShadowVector.X < -4.2f,
			"azimuth 180 flips light and shadow X direction");
	}

	// Elevation 90 deg points straight up (+Z).
	{
		VoxelLight::Computed const c = VoxelLight::Compute({0.0f, 90.0f, 6.0f});
		Check(Near(c.LightSource.Z, 1.0f, 1e-4f) && Near(c.LightSource.X, 0.0f, 1e-4f),
			"elevation 90 points light source straight up");
	}

	// Shadow offset scales cleanly and zero yields zero vector.
	{
		VoxelLight::Computed const zero = VoxelLight::Compute({0.0f, 45.0f, 0.0f});
		VoxelLight::Computed const doubled = VoxelLight::Compute({0.0f, 45.0f, 12.0f});
		VoxelLight::Computed const neg = VoxelLight::Compute({0.0f, 45.0f, -6.0f});
		Check(zero.ShadowVector.X == 0.0f && zero.ShadowVector.Y == 0.0f,
			"shadow offset 0 yields zero shadow vector");
		Check(Near(doubled.ShadowVector.X, -2.0f * neg.ShadowVector.X),
			"shadow offset 12 is opposite double offset -6");
	}
}

void Test_Sanitize_And_Diff(void)
{
	float const nan = std::numeric_limits<float>::quiet_NaN();
	float const inf = std::numeric_limits<float>::infinity();
	Check(VoxelLight::Sanitize_Angle(nan, 45.0f) == 45.0f, "NaN angle keeps fallback");
	Check(VoxelLight::Sanitize_Angle(inf, 0.0f) == 0.0f, "Inf angle keeps fallback");
	Check(VoxelLight::Sanitize_Angle(30.0f, 45.0f) == 30.0f, "finite angle passes through");
	Check(VoxelLight::Sanitize_Shadow_Offset(nan, 6.0f) == 6.0f, "NaN shadow offset keeps fallback");
	Check(VoxelLight::Sanitize_Shadow_Offset(inf, 6.0f) == 6.0f, "Inf shadow offset keeps fallback");
	Check(VoxelLight::Sanitize_Shadow_Offset(100.0f, 6.0f) == 64.0f, "shadow offset clamps high at +64");
	Check(VoxelLight::Sanitize_Shadow_Offset(-100.0f, 6.0f) == -64.0f, "shadow offset clamps low at -64");

	VoxelLight::Params const a{};
	Check(!VoxelLight::Params_Differ(a, a), "identical params do not differ");
	Check(VoxelLight::Params_Differ(a, {1.0f, 45.0f, 6.0f}), "azimuth change detected");
	Check(VoxelLight::Params_Differ(a, {0.0f, 46.0f, 6.0f}), "elevation change detected");
	Check(VoxelLight::Params_Differ(a, {0.0f, 45.0f, 7.0f}), "shadow offset change detected");
}

void Test_Source_Contracts(void)
{
	std::string const rules_cpp = Read_File("code/rules.cpp");
	Check(!rules_cpp.empty(), "rules.cpp is readable");

	std::string const apply_body = Extract_Function_Body(rules_cpp, "void RulesClass::Apply_Voxel_Light(");
	Check(apply_body.find("ObjectTypeClass::Clear_Voxel_Indexes();") != std::string::npos
		&& apply_body.find("VoxelTcCache.Clear();") != std::string::npos
		&& apply_body.find("Refresh_Voxel_Light_Vectors();") != std::string::npos,
		"Apply_Voxel_Light invalidates CPU/GPU voxel caches and light vectors");

	std::string const init_body = Extract_Function_Body(rules_cpp, "void RulesClass::Initialize(");
	Check(init_body.find("VoxelLightAzimuth = VoxelLight::DEFAULT_AZIMUTH_DEG;") != std::string::npos
		&& init_body.find("VoxelLightElevation = VoxelLight::DEFAULT_ELEVATION_DEG;") != std::string::npos
		&& init_body.find("VoxelShadowOffset = VoxelLight::DEFAULT_SHADOW_OFFSET;") != std::string::npos,
		"RulesClass::Initialize resets voxel light settings to defaults");

	std::string const ser_body = Extract_Function_Body(rules_cpp, "void RulesClass::Serialize(");
	std::string const crc_body = Extract_Function_Body(rules_cpp, "void RulesClass::Compute_CRC(");
	Check(!ser_body.empty() && ser_body.find("VoxelLightAzimuth") == std::string::npos
		&& ser_body.find("VoxelShadowOffset") == std::string::npos,
		"RulesClass::Serialize excludes local voxel light fields");
	Check(crc_body.find("VoxelLightAzimuth") == std::string::npos
		&& crc_body.find("VoxelShadowOffset") == std::string::npos,
		"RulesClass::Compute_CRC excludes local voxel light fields");
}

}

int main(void)
{
	Test_Default_Matches_Baseline();
	Test_Directional_Controls();
	Test_Sanitize_And_Diff();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
