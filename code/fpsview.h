/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Shared pure-C++20 contract for the FPS perspective view prototype.
// Zero engine, Win32, or bgfx dependencies so both renderer and unit tests include it directly.
//
// Unified right-handed Z-up 3D world space (mesh units):
//   +X = screen East  (+24.0 * (lx - ly) / 256.0)
//   +Y = screen North (-24.0 * (lx + ly) / 256.0)
//   +Z = Up           (lz * (33.94112550 / 256.0))
// One map cell side is 256 leptons = 24*sqrt(2) = 33.94112550 mesh units on all three axes.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>


enum class FpsCameraMode : int
{
	Off = 0,
	FreeRoam = 1,
	UnitPov = 2,
};


namespace FpsCoord
{
	inline constexpr double PI_D = 3.14159265358979323846;
	inline constexpr float PI_F = 3.14159265f;
	inline constexpr float DEG_TO_RAD_F = PI_F / 180.0f;
	inline constexpr float RAD_TO_DEG_F = 180.0f / PI_F;

	inline constexpr double CELL_LEPTONS = 256.0;
	inline constexpr double LEVEL_LEPTONS = 104.0;
	inline constexpr double CELL_MESH_UNITS = 33.94112549695428;	// 24 * sqrt(2)
	inline constexpr double LEPTON_TO_MESH = CELL_MESH_UNITS / CELL_LEPTONS;
	inline constexpr double MESH_TO_LEPTON = CELL_LEPTONS / CELL_MESH_UNITS;
	inline constexpr double ISO_XY_SCALE = 24.0 / CELL_LEPTONS;
	inline constexpr double INV_ISO_XY_SCALE = CELL_LEPTONS / 48.0;

	// Converts simulation world leptons (lx, ly, lz) to right-handed Z-up mesh units (East, North, Up).
	inline void Lepton_To_World(double lx, double ly, double lz, float (&out_world)[3]) noexcept
	{
		out_world[0] = static_cast<float>(ISO_XY_SCALE * (lx - ly));
		out_world[1] = static_cast<float>(-ISO_XY_SCALE * (lx + ly));
		out_world[2] = static_cast<float>(LEPTON_TO_MESH * lz);
	}

	// Exact inverse of Lepton_To_World.
	inline void World_To_Lepton(float wx, float wy, float wz, double (&out_lepton)[3]) noexcept
	{
		out_lepton[0] = INV_ISO_XY_SCALE * (static_cast<double>(wx) - static_cast<double>(wy));
		out_lepton[1] = INV_ISO_XY_SCALE * (-static_cast<double>(wx) - static_cast<double>(wy));
		out_lepton[2] = MESH_TO_LEPTON * static_cast<double>(wz);
	}

	inline void Cell_To_Lepton_Center(int cx, int cy, double & out_lx, double & out_ly) noexcept
	{
		out_lx = (static_cast<double>(cx) + 0.5) * CELL_LEPTONS;
		out_ly = (static_cast<double>(cy) + 0.5) * CELL_LEPTONS;
	}

	inline void Lepton_To_Cell(double lx, double ly, int & out_cx, int & out_cy) noexcept
	{
		out_cx = static_cast<int>(std::floor(lx / CELL_LEPTONS));
		out_cy = static_cast<int>(std::floor(ly / CELL_LEPTONS));
	}
}


// Camera state produced each frame by camera-lead and read by render-lead.
// Render-lead builds View/Proj via bx::mtxLookAt / bx::mtxProj from EyeWorld, Forward, Up, FovYDeg, NearZ, FarZ.
struct FpsViewState
{
	bool Active = false;
	FpsCameraMode Mode = FpsCameraMode::Off;

	double EyeLepton[3] = { 0.0, 0.0, 0.0 };
	float EyeWorld[3] = { 0.0f, 0.0f, 0.0f };

	// Orthonormal right-handed basis in FpsCoord world space (East, North, Up).
	float Forward[3] = { 0.0f, 1.0f, 0.0f };
	float Right[3] = { 1.0f, 0.0f, 0.0f };
	float Up[3] = { 0.0f, 0.0f, 1.0f };

	// YawRad: 0 = +Y (screen North), increases clockwise (+PI/2 = +X East).
	// PitchRad: 0 = level horizon, positive = look up (+Z), clamped to [-82 deg, +82 deg].
	// RollRad: positive = bank right wing down.
	float YawRad = 0.0f;
	float PitchRad = 0.0f;
	float RollRad = 0.0f;

	float FovYDeg = 68.0f;
	float NearZ = 2.0f;
	float FarZ = 3500.0f;

	// Attached object in UnitPov mode (skipped by render-lead so the camera does not clip its own hull).
	void const * HideObject = nullptr;
	int AttachedObjectId = -1;

	bool ShowReticle = true;
	char StatusText[96] = {};
};


inline constexpr float FPS_DEFAULT_FOV_DEG = 68.0f;
inline constexpr float FPS_MIN_FOV_DEG = 45.0f;
inline constexpr float FPS_MAX_FOV_DEG = 100.0f;
inline constexpr float FPS_DEFAULT_NEAR_Z = 2.0f;
inline constexpr float FPS_DEFAULT_FAR_Z = 3500.0f;
inline constexpr float FPS_MAX_PITCH_RAD = 82.0f * FpsCoord::DEG_TO_RAD_F;


inline float FpsCamera_Wrap_Angle(float rad) noexcept
{
	float const two_pi = 2.0f * FpsCoord::PI_F;
	rad = std::fmod(rad + FpsCoord::PI_F, two_pi);
	if (rad < 0.0f) {
		rad += two_pi;
	}
	return(rad - FpsCoord::PI_F);
}


inline float FpsCamera_Clamp_Pitch(float pitch_rad) noexcept
{
	return(std::clamp(pitch_rad, -FPS_MAX_PITCH_RAD, FPS_MAX_PITCH_RAD));
}


inline float FpsCamera_Clamp_Fov(float fov_deg) noexcept
{
	return(std::clamp(fov_deg, FPS_MIN_FOV_DEG, FPS_MAX_FOV_DEG));
}


// Converts a 16-bit engine facing (0 = grid North/-Coord.Y, 0x4000 = grid East/+Coord.X, clockwise)
// to FpsWorld YawRad (0 = screen North/+W.y, +PI/2 = screen East/+W.x, clockwise).
// Verified against DirType::Direction (face.h), VoxelFacing::Exact_Radian (voxel.cpp), and vs_gpumesh.sc.
inline float FpsCamera_Facing16_To_YawRad(std::uint16_t facing16) noexcept
{
	double const grid_rad = static_cast<double>(facing16) * (2.0 * FpsCoord::PI_D / 65536.0);
	return(FpsCamera_Wrap_Angle(static_cast<float>(FpsCoord::PI_D * 0.25 + grid_rad)));
}


// Builds orthonormal right-handed Forward, Right, Up basis vectors from YawRad, PitchRad, RollRad.
inline void FpsCamera_Build_Basis(
	float yaw_rad,
	float pitch_rad,
	float roll_rad,
	float (&out_forward)[3],
	float (&out_right)[3],
	float (&out_up)[3]) noexcept
{
	float const cp = std::cos(pitch_rad);
	float const sp = std::sin(pitch_rad);
	float const cy = std::cos(yaw_rad);
	float const sy = std::sin(yaw_rad);

	out_forward[0] = cp * sy;
	out_forward[1] = cp * cy;
	out_forward[2] = sp;

	// Horizontal right = normalize(Forward x WorldUp(0,0,1)) = (cos(yaw), -sin(yaw), 0).
	float const rx0 = cy;
	float const ry0 = -sy;
	float const rz0 = 0.0f;

	// Unrolled up = Right0 x Forward.
	float const ux0 = ry0 * out_forward[2] - rz0 * out_forward[1];
	float const uy0 = rz0 * out_forward[0] - rx0 * out_forward[2];
	float const uz0 = rx0 * out_forward[1] - ry0 * out_forward[0];

	if (std::fabs(roll_rad) > 1.0e-5f) {
		float const cr = std::cos(roll_rad);
		float const sr = std::sin(roll_rad);
		out_right[0] = rx0 * cr - ux0 * sr;
		out_right[1] = ry0 * cr - uy0 * sr;
		out_right[2] = rz0 * cr - uz0 * sr;
		out_up[0] = ux0 * cr + rx0 * sr;
		out_up[1] = uy0 * cr + ry0 * sr;
		out_up[2] = uz0 * cr + rz0 * sr;
	} else {
		out_right[0] = rx0;
		out_right[1] = ry0;
		out_right[2] = rz0;
		out_up[0] = ux0;
		out_up[1] = uy0;
		out_up[2] = uz0;
	}
}


// Syncs EyeWorld and Forward/Right/Up on an FpsViewState from EyeLepton, YawRad, PitchRad, RollRad.
inline void FpsCamera_Refresh_Derived(FpsViewState & state) noexcept
{
	state.YawRad = FpsCamera_Wrap_Angle(state.YawRad);
	state.PitchRad = FpsCamera_Clamp_Pitch(state.PitchRad);
	state.FovYDeg = FpsCamera_Clamp_Fov(state.FovYDeg);
	FpsCoord::Lepton_To_World(state.EyeLepton[0], state.EyeLepton[1], state.EyeLepton[2], state.EyeWorld);
	FpsCamera_Build_Basis(state.YawRad, state.PitchRad, state.RollRad, state.Forward, state.Right, state.Up);
}


// Eye-height presets in leptons above an object's base coordinate (or terrain ground for FreeRoam).
namespace FpsEyeHeight
{
	inline constexpr double FREE_ROAM_DEFAULT = 110.0;
	inline constexpr double FREE_ROAM_MIN_AGL = 35.0;
	inline constexpr double FREE_ROAM_MAX_AGL = 3200.0;
	inline constexpr double INFANTRY_STAND = 65.0;
	inline constexpr double INFANTRY_PRONE = 22.0;
	inline constexpr double VEHICLE_STANDARD = 110.0;
	inline constexpr double VEHICLE_WALKER = 190.0;
	inline constexpr double AIRCRAFT_COCKPIT = 42.0;
	inline constexpr double BUILDING_ROOF = 220.0;

	inline constexpr double VEHICLE_FORWARD_OFFSET = 32.0;
	inline constexpr double AIRCRAFT_FORWARD_OFFSET = 64.0;

	enum class UnitKind : int
	{
		InfantryStand = 0,
		InfantryProne = 1,
		VehicleStandard = 2,
		VehicleWalker = 3,
		Aircraft = 4,
		Building = 5,
	};

	inline double Offset_Z(UnitKind kind) noexcept
	{
		switch (kind) {
			case UnitKind::InfantryStand: return(INFANTRY_STAND);
			case UnitKind::InfantryProne: return(INFANTRY_PRONE);
			case UnitKind::VehicleStandard: return(VEHICLE_STANDARD);
			case UnitKind::VehicleWalker: return(VEHICLE_WALKER);
			case UnitKind::Aircraft: return(AIRCRAFT_COCKPIT);
			case UnitKind::Building: return(BUILDING_ROOF);
		}
		return(VEHICLE_STANDARD);
	}

	inline double Forward_Offset(UnitKind kind) noexcept
	{
		switch (kind) {
			case UnitKind::VehicleStandard:
			case UnitKind::VehicleWalker:
				return(VEHICLE_FORWARD_OFFSET);
			case UnitKind::Aircraft:
				return(AIRCRAFT_FORWARD_OFFSET);
			default:
				return(0.0);
		}
	}
}


// Pure FreeRoam step integrator in world space; outputs updated EyeLepton and HeightOffsetAgl.
struct FpsMoveInput
{
	float Forward = 0.0f;	// -1..+1 (W/S)
	float Strafe = 0.0f;	// -1..+1 (D/A)
	float Vertical = 0.0f;	// -1..+1 (Space/C)
	float TurnYaw = 0.0f;	// -1..+1 (Right/Left or E/Q)
	float TurnPitch = 0.0f;	// -1..+1 (Up/Down)
	bool Sprint = false;
	bool Creep = false;
};


inline void FpsCamera_Integrate_Move(
	FpsMoveInput const & move,
	float dt_sec,
	float & yaw_rad,
	float & pitch_rad,
	double (&eye_lepton)[3],
	double & height_agl_leptons,
	double base_speed_leptons_per_sec = 768.0,
	double vert_speed_leptons_per_sec = 384.0,
	float key_turn_rad_per_sec = 1.85f) noexcept
{
	float const dt = std::clamp(dt_sec, 0.0f, 0.1f);
	yaw_rad = FpsCamera_Wrap_Angle(yaw_rad + move.TurnYaw * key_turn_rad_per_sec * dt);
	pitch_rad = FpsCamera_Clamp_Pitch(pitch_rad + move.TurnPitch * (key_turn_rad_per_sec * 0.8f) * dt);

	double speed_mul = 1.0;
	if (move.Sprint) {
		speed_mul = 2.6;
	} else if (move.Creep) {
		speed_mul = 0.35;
	}

	float fwd_in = move.Forward;
	float str_in = move.Strafe;
	float const planar_len = std::sqrt(fwd_in * fwd_in + str_in * str_in);
	if (planar_len > 1.0f) {
		fwd_in /= planar_len;
		str_in /= planar_len;
	}

	// Move horizontally along the camera's ground-projected heading (East/North -> leptons).
	float const sy = std::sin(yaw_rad);
	float const cy = std::cos(yaw_rad);
	double const dist_mesh = base_speed_leptons_per_sec * speed_mul * static_cast<double>(dt) * FpsCoord::LEPTON_TO_MESH;
	double const dwx = (static_cast<double>(sy) * fwd_in + static_cast<double>(cy) * str_in) * dist_mesh;
	double const dwy = (static_cast<double>(cy) * fwd_in - static_cast<double>(sy) * str_in) * dist_mesh;

	double dlep[3] = {};
	FpsCoord::World_To_Lepton(static_cast<float>(dwx), static_cast<float>(dwy), 0.0f, dlep);
	eye_lepton[0] += dlep[0];
	eye_lepton[1] += dlep[1];

	height_agl_leptons = std::clamp(
		height_agl_leptons + static_cast<double>(move.Vertical) * vert_speed_leptons_per_sec * speed_mul * static_cast<double>(dt),
		FpsEyeHeight::FREE_ROAM_MIN_AGL,
		FpsEyeHeight::FREE_ROAM_MAX_AGL);
}


// Six inward-facing frustum planes in FpsCoord world space (a*x + b*y + c*z + d >= 0 is inside).
struct FpsFrustum
{
	float Planes[6][4] = {};	// 0=Near, 1=Far, 2=Left, 3=Right, 4=Bottom, 5=Top
	float Eye[3] = {};
	float Forward[3] = { 0.0f, 1.0f, 0.0f };
	float Right[3] = { 1.0f, 0.0f, 0.0f };
	float Up[3] = { 0.0f, 0.0f, 1.0f };
	float NearZ = FPS_DEFAULT_NEAR_Z;
	float FarZ = FPS_DEFAULT_FAR_Z;
	float TanHalfY = 0.6745f;
	float TanHalfX = 1.2f;

	static void Set_Plane(float (&plane)[4], float nx, float ny, float nz, float px, float py, float pz) noexcept
	{
		float const len = std::sqrt(nx * nx + ny * ny + nz * nz);
		if (len > 1.0e-6f) {
			nx /= len;
			ny /= len;
			nz /= len;
		}
		plane[0] = nx;
		plane[1] = ny;
		plane[2] = nz;
		plane[3] = -(nx * px + ny * py + nz * pz);
	}

	static FpsFrustum Build(FpsViewState const & state, float aspect) noexcept
	{
		FpsFrustum f;
		float const safe_aspect = std::clamp(aspect, 0.25f, 8.0f);
		float const fov_rad = FpsCamera_Clamp_Fov(state.FovYDeg) * FpsCoord::DEG_TO_RAD_F;
		f.TanHalfY = std::tan(fov_rad * 0.5f);
		f.TanHalfX = f.TanHalfY * safe_aspect;
		f.NearZ = std::max(state.NearZ, 0.1f);
		f.FarZ = std::max(state.FarZ, f.NearZ + 1.0f);
		for (int i = 0; i < 3; ++i) {
			f.Eye[i] = state.EyeWorld[i];
			f.Forward[i] = state.Forward[i];
			f.Right[i] = state.Right[i];
			f.Up[i] = state.Up[i];
		}

		// Near and Far planes.
		Set_Plane(f.Planes[0], f.Forward[0], f.Forward[1], f.Forward[2],
			f.Eye[0] + f.Forward[0] * f.NearZ,
			f.Eye[1] + f.Forward[1] * f.NearZ,
			f.Eye[2] + f.Forward[2] * f.NearZ);
		Set_Plane(f.Planes[1], -f.Forward[0], -f.Forward[1], -f.Forward[2],
			f.Eye[0] + f.Forward[0] * f.FarZ,
			f.Eye[1] + f.Forward[1] * f.FarZ,
			f.Eye[2] + f.Forward[2] * f.FarZ);

		// Left and Right planes.
		Set_Plane(f.Planes[2],
			f.Forward[0] * f.TanHalfX + f.Right[0],
			f.Forward[1] * f.TanHalfX + f.Right[1],
			f.Forward[2] * f.TanHalfX + f.Right[2],
			f.Eye[0], f.Eye[1], f.Eye[2]);
		Set_Plane(f.Planes[3],
			f.Forward[0] * f.TanHalfX - f.Right[0],
			f.Forward[1] * f.TanHalfX - f.Right[1],
			f.Forward[2] * f.TanHalfX - f.Right[2],
			f.Eye[0], f.Eye[1], f.Eye[2]);

		// Bottom and Top planes.
		Set_Plane(f.Planes[4],
			f.Forward[0] * f.TanHalfY + f.Up[0],
			f.Forward[1] * f.TanHalfY + f.Up[1],
			f.Forward[2] * f.TanHalfY + f.Up[2],
			f.Eye[0], f.Eye[1], f.Eye[2]);
		Set_Plane(f.Planes[5],
			f.Forward[0] * f.TanHalfY - f.Up[0],
			f.Forward[1] * f.TanHalfY - f.Up[1],
			f.Forward[2] * f.TanHalfY - f.Up[2],
			f.Eye[0], f.Eye[1], f.Eye[2]);

		return(f);
	}

	bool Sphere_Visible(float cx, float cy, float cz, float radius) const noexcept
	{
		for (int i = 0; i < 6; ++i) {
			float const dist = Planes[i][0] * cx + Planes[i][1] * cy + Planes[i][2] * cz + Planes[i][3];
			if (dist < -radius) {
				return(false);
			}
		}
		return(true);
	}

	bool Aabb_Visible(float min_x, float min_y, float min_z, float max_x, float max_y, float max_z) const noexcept
	{
		for (int i = 0; i < 6; ++i) {
			float const px = (Planes[i][0] >= 0.0f) ? max_x : min_x;
			float const py = (Planes[i][1] >= 0.0f) ? max_y : min_y;
			float const pz = (Planes[i][2] >= 0.0f) ? max_z : min_z;
			if (Planes[i][0] * px + Planes[i][1] * py + Planes[i][2] * pz + Planes[i][3] < 0.0f) {
				return(false);
			}
		}
		return(true);
	}

	bool Cell_Visible(int cell_x, int cell_y, float z_min_world, float z_max_world) const noexcept
	{
		double lx = 0.0;
		double ly = 0.0;
		FpsCoord::Cell_To_Lepton_Center(cell_x, cell_y, lx, ly);
		float center[3] = {};
		FpsCoord::Lepton_To_World(lx, ly, 0.0, center);
		float const half_xy = 24.5f;	// Cell diamond half-span in screen-aligned East/North axes is 24 mu.
		return(Aabb_Visible(
			center[0] - half_xy, center[1] - half_xy, z_min_world,
			center[0] + half_xy, center[1] + half_xy, z_max_world));
	}

	// Tight integer cell rectangle covering the 8 frustum corners up to max_dist_world, clamped to map bounds.
	void Horizontal_Cell_Bounds(
		float max_dist_world,
		int map_min_x,
		int map_min_y,
		int map_max_x,
		int map_max_y,
		int & out_min_x,
		int & out_min_y,
		int & out_max_x,
		int & out_max_y) const noexcept
	{
		float const far_d = std::clamp(max_dist_world, NearZ, FarZ);
		float const dists[2] = { NearZ, far_d };
		int min_cx = map_max_x;
		int min_cy = map_max_y;
		int max_cx = map_min_x;
		int max_cy = map_min_y;

		auto expand = [&](float wx, float wy) {
			double lep[3] = {};
			FpsCoord::World_To_Lepton(wx, wy, 0.0f, lep);
			int cx = 0;
			int cy = 0;
			FpsCoord::Lepton_To_Cell(lep[0], lep[1], cx, cy);
			min_cx = std::min(min_cx, cx);
			min_cy = std::min(min_cy, cy);
			max_cx = std::max(max_cx, cx);
			max_cy = std::max(max_cy, cy);
		};

		expand(Eye[0], Eye[1]);
		for (int di = 0; di < 2; ++di) {
			float const d = dists[di];
			float const hx = d * TanHalfX;
			float const hy = d * TanHalfY;
			float const cx = Eye[0] + Forward[0] * d;
			float const cy = Eye[1] + Forward[1] * d;
			for (int sx = -1; sx <= 1; sx += 2) {
				for (int sy = -1; sy <= 1; sy += 2) {
					float const wx = cx + Right[0] * (hx * sx) + Up[0] * (hy * sy);
					float const wy = cy + Right[1] * (hx * sx) + Up[1] * (hy * sy);
					expand(wx, wy);
				}
			}
		}

		int const pad = 2;
		out_min_x = std::clamp(min_cx - pad, map_min_x, map_max_x);
		out_min_y = std::clamp(min_cy - pad, map_min_y, map_max_y);
		out_max_x = std::clamp(max_cx + pad, map_min_x, map_max_x);
		out_max_y = std::clamp(max_cy + pad, map_min_y, map_max_y);
	}
};


// Pure gating predicate: FPS view may activate or remain active only when Developer mode + FpsView
// are both enabled and the engine is in an interactive match view (not a modal dialog or LivePlay).
inline bool FpsCamera_Feature_Allowed(
	bool dev_enabled,
	bool dev_fps_view,
	bool scenario_active,
	bool game_active,
	bool debug_map,
	bool has_tactical,
	bool in_dialog,
	bool liveplay_active) noexcept
{
	return(dev_enabled && dev_fps_view && scenario_active && game_active && !debug_map && has_tactical && !in_dialog && !liveplay_active);
}


// Pure parser for [Benchmark] FpsShot<n> specifications used by viewdiag.cpp and unit tests.
// Supported forms:
//   frame:free:<x>:<y>:<z_agl>:<yaw_deg>:<pitch_deg>[:<fov_deg>]
//     <x> / <y> may be cell coordinates (e.g. 42) or relative to local base ("base+4", "base-3", "base").
//   frame:unit[:<yaw_off_deg>[:<pitch_off_deg>[:<fov_deg>]]]
//   frame:off
//   frame:toggle
enum class FpsShotKind : int
{
	Invalid = 0,
	FreeRoam = 1,
	UnitPov = 2,
	Off = 3,
	Toggle = 4,
};

struct FpsShotSpec
{
	int Frame = -1;
	FpsShotKind Kind = FpsShotKind::Invalid;
	bool RelBaseX = false;
	bool RelBaseY = false;
	int CellX = 0;
	int CellY = 0;
	float HeightAglLeptons = static_cast<float>(FpsEyeHeight::FREE_ROAM_DEFAULT);
	float YawDeg = 0.0f;
	float PitchDeg = -8.0f;
	float FovDeg = FPS_DEFAULT_FOV_DEG;
	bool HasFov = false;
};


inline bool FpsShot_Parse_Coord_Token(char const * token, bool & out_rel_base, int & out_value) noexcept
{
	if (token == nullptr || token[0] == '\0') {
		return(false);
	}
	if (std::strncmp(token, "base", 4) == 0 || std::strncmp(token, "BASE", 4) == 0) {
		out_rel_base = true;
		char const * rest = token + 4;
		if (*rest == '\0') {
			out_value = 0;
			return(true);
		}
		if (*rest != '+' && *rest != '-') {
			return(false);
		}
		char * end = nullptr;
		long const v = std::strtol(rest, &end, 10);
		if (end == rest || *end != '\0') {
			return(false);
		}
		out_value = static_cast<int>(v);
		return(true);
	}
	out_rel_base = false;
	char * end = nullptr;
	long const v = std::strtol(token, &end, 10);
	if (end == token || *end != '\0') {
		return(false);
	}
	out_value = static_cast<int>(v);
	return(true);
}


inline bool FpsShot_Parse(char const * text, FpsShotSpec & out) noexcept
{
	out = FpsShotSpec();
	if (text == nullptr || text[0] == '\0') {
		return(false);
	}

	char buf[160];
	std::snprintf(buf, sizeof(buf), "%s", text);

	char const * toks[10] = {};
	int count = 0;
	char * p = buf;
	while (count < 10) {
		toks[count++] = p;
		char * colon = std::strchr(p, ':');
		if (colon == nullptr) {
			break;
		}
		*colon = '\0';
		p = colon + 1;
	}
	if (count < 2) {
		return(false);
	}

	char * end = nullptr;
	long const frame = std::strtol(toks[0], &end, 10);
	if (end == toks[0] || *end != '\0' || frame < 0) {
		return(false);
	}
	out.Frame = static_cast<int>(frame);

	auto parse_float = [](char const * s, float & v) -> bool {
		if (s == nullptr || s[0] == '\0') {
			return(false);
		}
		char * e = nullptr;
		float const f = std::strtof(s, &e);
		if (e == s || *e != '\0' || !std::isfinite(f)) {
			return(false);
		}
		v = f;
		return(true);
	};

	if (std::strcmp(toks[1], "off") == 0 || std::strcmp(toks[1], "OFF") == 0) {
		out.Kind = FpsShotKind::Off;
		return(true);
	}

	if (std::strcmp(toks[1], "toggle") == 0 || std::strcmp(toks[1], "TOGGLE") == 0) {
		out.Kind = FpsShotKind::Toggle;
		return(true);
	}

	if (std::strcmp(toks[1], "unit") == 0 || std::strcmp(toks[1], "UNIT") == 0) {
		out.Kind = FpsShotKind::UnitPov;
		out.YawDeg = 0.0f;
		out.PitchDeg = -4.0f;
		if (count >= 3 && !parse_float(toks[2], out.YawDeg)) {
			return(false);
		}
		if (count >= 4 && !parse_float(toks[3], out.PitchDeg)) {
			return(false);
		}
		if (count >= 5) {
			if (!parse_float(toks[4], out.FovDeg)) {
				return(false);
			}
			out.FovDeg = FpsCamera_Clamp_Fov(out.FovDeg);
			out.HasFov = true;
		}
		return(true);
	}

	if (std::strcmp(toks[1], "free") == 0 || std::strcmp(toks[1], "FREE") == 0) {
		if (count < 7) {
			return(false);
		}
		out.Kind = FpsShotKind::FreeRoam;
		if (!FpsShot_Parse_Coord_Token(toks[2], out.RelBaseX, out.CellX)
			|| !FpsShot_Parse_Coord_Token(toks[3], out.RelBaseY, out.CellY)
			|| !parse_float(toks[4], out.HeightAglLeptons)
			|| !parse_float(toks[5], out.YawDeg)
			|| !parse_float(toks[6], out.PitchDeg)) {
			return(false);
		}
		out.HeightAglLeptons = static_cast<float>(std::clamp(
			static_cast<double>(out.HeightAglLeptons),
			FpsEyeHeight::FREE_ROAM_MIN_AGL,
			FpsEyeHeight::FREE_ROAM_MAX_AGL));
		if (count >= 8) {
			if (!parse_float(toks[7], out.FovDeg)) {
				return(false);
			}
			out.FovDeg = FpsCamera_Clamp_Fov(out.FovDeg);
			out.HasFov = true;
		}
		return(true);
	}

	return(false);
}
