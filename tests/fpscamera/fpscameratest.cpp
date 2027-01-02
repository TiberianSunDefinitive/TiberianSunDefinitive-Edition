/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for pure FPS camera math, frustum culling, FpsShot parsing, and Developer toggle
// gating / SUN.INI [Developer] FpsView persistence + auto-exit behavior.

#include "devoptions.h"
#include "fpscamera.h"
#include "fpsview.h"
#include "ini.h"
#include "xpipe.h"
#include "xstraw.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <type_traits>


namespace
{
	bool StubStatsOverlay = false;
	bool StubFpsActive = false;
	int StubFpsExitCount = 0;

	void Load_Ini_Text(INIClass & ini, char const * text)
	{
		BufferStraw straw(text, static_cast<int>(std::strlen(text)));
		ini.Load(straw, false);
	}

	std::string Save_Ini_Text(INIClass const & ini)
	{
		std::string buf(65536, '\0');
		BufferPipe pipe(buf.data(), static_cast<int>(buf.size()));
		int const len = ini.Save(pipe);
		buf.resize(len > 0 ? static_cast<size_t>(len) : 0);
		return(buf);
	}
}

void Backend_Set_Stats_Overlay(bool enabled)
{
	StubStatsOverlay = enabled;
}

namespace FpsCamera
{
	bool Active(void)
	{
		return(StubFpsActive);
	}

	void Exit(void)
	{
		StubFpsActive = false;
		StubFpsExitCount++;
	}
}


namespace
{
	int Failures = 0;

	void Check(bool condition, char const * what)
	{
		std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
		if (!condition) {
			Failures++;
		}
	}

	bool Near(double a, double b, double eps = 1.0e-4)
	{
		return(std::fabs(a - b) <= eps);
	}

	float Dot3(float const a[3], float const b[3])
	{
		return(a[0] * b[0] + a[1] * b[1] + a[2] * b[2]);
	}

	float Len3(float const a[3])
	{
		return(std::sqrt(Dot3(a, a)));
	}
}


int main()
{
	// 1. Lepton <-> unified right-handed Z-up mesh world coordinate round-trip and isotropy.
	{
		double const cases[][3] = {
			{ 0.0, 0.0, 0.0 },
			{ 256.0, 0.0, 0.0 },
			{ 0.0, 256.0, 0.0 },
			{ 1280.0, 2304.0, 416.0 },
			{ 8192.0, 1536.0, 1040.0 },
		};
		bool rt_ok = true;
		for (auto const & c : cases) {
			float w[3] = {};
			double back[3] = {};
			FpsCoord::Lepton_To_World(c[0], c[1], c[2], w);
			FpsCoord::World_To_Lepton(w[0], w[1], w[2], back);
			rt_ok = rt_ok && Near(back[0], c[0], 0.05) && Near(back[1], c[1], 0.05) && Near(back[2], c[2], 0.05);
		}
		Check(rt_ok, "Lepton_To_World and World_To_Lepton round-trip across map coordinates");

		float w_dx[3] = {};
		float w_dy[3] = {};
		float w_dz[3] = {};
		FpsCoord::Lepton_To_World(256.0, 0.0, 0.0, w_dx);
		FpsCoord::Lepton_To_World(0.0, 256.0, 0.0, w_dy);
		FpsCoord::Lepton_To_World(0.0, 0.0, 256.0, w_dz);
		Check(Near(Len3(w_dx), FpsCoord::CELL_MESH_UNITS, 1.0e-3)
			&& Near(Len3(w_dy), FpsCoord::CELL_MESH_UNITS, 1.0e-3)
			&& Near(Len3(w_dz), FpsCoord::CELL_MESH_UNITS, 1.0e-3)
			&& Near(Dot3(w_dx, w_dy), 0.0, 1.0e-3),
			"1 cell (256 leptons) maps isotropically to 24*sqrt(2) mesh units on orthogonal axes");
	}

	// 2. 16-bit engine facing -> FpsWorld yaw agrees with simulation grid movement in Lepton_To_World.
	{
		struct FacingCheck { std::uint16_t Facing16; double Dlx; double Dly; };
		FacingCheck const checks[] = {
			{ 0x0000,    0.0, -256.0 },	// DIR_N  -> top-right (+E, +N)
			{ 0x2000,  256.0, -256.0 },	// DIR_NE -> pure screen East (+X)
			{ 0x4000,  256.0,    0.0 },	// DIR_E  -> bottom-right (+E, -N)
			{ 0x6000,  256.0,  256.0 },	// DIR_SE -> pure screen South (-Y)
			{ 0x8000,    0.0,  256.0 },	// DIR_S  -> bottom-left (-E, -N)
			{ 0xA000, -256.0,  256.0 },	// DIR_SW -> pure screen West (-X)
			{ 0xC000, -256.0,    0.0 },	// DIR_W  -> top-left (-E, +N)
			{ 0xE000, -256.0, -256.0 },	// DIR_NW -> pure screen North (+Y)
		};
		bool all_match = true;
		for (auto const & fc : checks) {
			float const yaw = FpsCamera_Facing16_To_YawRad(fc.Facing16);
			float fwd[3] = {}, right[3] = {}, up[3] = {};
			FpsCamera_Build_Basis(yaw, 0.0f, 0.0f, fwd, right, up);
			float move_w[3] = {};
			FpsCoord::Lepton_To_World(fc.Dlx, fc.Dly, 0.0, move_w);
			float const len = Len3(move_w);
			float const dot = (fwd[0] * move_w[0] + fwd[1] * move_w[1]) / len;
			all_match = all_match && Near(dot, 1.0, 1.0e-4);
		}
		Check(all_match, "Facing16_To_YawRad aligns with grid motion across all 8 compass directions");
	}

	// 3. Camera basis orthonormality, right-handedness, and roll invariance.
	{
		bool ortho = true;
		for (int yi = -6; yi <= 6; ++yi) {
			for (int pi = -3; pi <= 3; ++pi) {
				for (int ri = -1; ri <= 1; ++ri) {
					float const yaw = yi * 0.5f;
					float const pitch = FpsCamera_Clamp_Pitch(pi * 0.4f);
					float const roll = ri * 0.25f;
					float f[3] = {}, r[3] = {}, u[3] = {};
					FpsCamera_Build_Basis(yaw, pitch, roll, f, r, u);
					float const cross_x = r[1] * f[2] - r[2] * f[1];
					float const cross_y = r[2] * f[0] - r[0] * f[2];
					float const cross_z = r[0] * f[1] - r[1] * f[0];
					ortho = ortho
						&& Near(Len3(f), 1.0, 1.0e-4)
						&& Near(Len3(r), 1.0, 1.0e-4)
						&& Near(Len3(u), 1.0, 1.0e-4)
						&& Near(Dot3(f, r), 0.0, 1.0e-4)
						&& Near(Dot3(f, u), 0.0, 1.0e-4)
						&& Near(Dot3(r, u), 0.0, 1.0e-4)
						&& Near(cross_x, u[0], 1.0e-4)
						&& Near(cross_y, u[1], 1.0e-4)
						&& Near(cross_z, u[2], 1.0e-4);
				}
			}
		}
		Check(ortho, "FpsCamera_Build_Basis produces right-handed orthonormal frames with roll");
		Check(FpsCamera_Clamp_Pitch(2.0f) <= FPS_MAX_PITCH_RAD && FpsCamera_Clamp_Pitch(-2.0f) >= -FPS_MAX_PITCH_RAD,
			"pitch clamping avoids gimbal singularities");
	}

	// 4. FreeRoam movement integration: forward, strafe, sprint/creep, altitude clamping.
	{
		float yaw = 0.0f;	// Looking +Y (screen North).
		float pitch = 0.0f;
		double eye[3] = { 2560.0, 2560.0, 110.0 };
		double agl = FpsEyeHeight::FREE_ROAM_DEFAULT;
		float start_w[3] = {};
		FpsCoord::Lepton_To_World(eye[0], eye[1], eye[2], start_w);

		FpsMoveInput fwd_move;
		fwd_move.Forward = 1.0f;
		FpsCamera_Integrate_Move(fwd_move, 0.1f, yaw, pitch, eye, agl);
		float after_fwd[3] = {};
		FpsCoord::Lepton_To_World(eye[0], eye[1], eye[2], after_fwd);
		Check(after_fwd[1] > start_w[1] + 5.0f && Near(after_fwd[0], start_w[0], 0.01),
			"moving forward at yaw=0 advances purely along +North (W.y)");

		FpsMoveInput strafe_move;
		strafe_move.Strafe = 1.0f;
		strafe_move.Sprint = true;
		FpsCamera_Integrate_Move(strafe_move, 0.1f, yaw, pitch, eye, agl);
		float after_strafe[3] = {};
		FpsCoord::Lepton_To_World(eye[0], eye[1], eye[2], after_strafe);
		Check(after_strafe[0] > after_fwd[0] + 15.0f && Near(after_strafe[1], after_fwd[1], 0.01),
			"strafing right with Sprint advances faster along +East (W.x)");

		FpsMoveInput drop_move;
		drop_move.Vertical = -1.0f;
		for (int i = 0; i < 40; ++i) {
			FpsCamera_Integrate_Move(drop_move, 0.1f, yaw, pitch, eye, agl);
		}
		Check(Near(agl, FpsEyeHeight::FREE_ROAM_MIN_AGL, 1.0e-3),
			"lowering FreeRoam altitude clamps cleanly above terrain surface");
	}

	// 5. Frustum visibility & horizontal cell bounds.
	{
		FpsViewState st;
		st.Active = true;
		st.Mode = FpsCameraMode::FreeRoam;
		st.EyeLepton[0] = 30.0 * 256.0;
		st.EyeLepton[1] = 30.0 * 256.0;
		st.EyeLepton[2] = 110.0;
		st.YawRad = 0.0f;	// +W.y (screen North)
		st.PitchRad = 0.0f;
		st.FovYDeg = 68.0f;
		st.NearZ = 2.0f;
		st.FarZ = 2000.0f;
		FpsCamera_Refresh_Derived(st);

		FpsFrustum const fr = FpsFrustum::Build(st, 16.0f / 9.0f);
		float const ex = st.EyeWorld[0];
		float const ey = st.EyeWorld[1];
		float const ez = st.EyeWorld[2];
		Check(fr.Sphere_Visible(ex, ey + 200.0f, ez, 10.0f), "point straight ahead inside near..far is visible");
		Check(!fr.Sphere_Visible(ex, ey - 100.0f, ez, 10.0f), "point behind camera is culled");
		Check(!fr.Sphere_Visible(ex, ey + 2500.0f, ez, 10.0f), "point beyond FarZ is culled");
		Check(!fr.Sphere_Visible(ex + 500.0f, ey + 100.0f, ez, 10.0f), "point far outside right frustum plane is culled");
		Check(fr.Cell_Visible(25, 25, 0.0f, 100.0f), "cell directly ahead of camera in North (-cx,-cy) direction is visible");
		Check(!fr.Cell_Visible(38, 38, 0.0f, 100.0f), "cell well behind camera in South (+cx,+cy) direction is culled");

		int min_x = 0, min_y = 0, max_x = 0, max_y = 0;
		fr.Horizontal_Cell_Bounds(600.0f, 0, 0, 127, 127, min_x, min_y, max_x, max_y);
		Check(min_x <= 25 && max_x >= 30 && min_y <= 25 && max_y >= 30 && min_x >= 0 && max_x <= 127,
			"Horizontal_Cell_Bounds covers the camera and cells ahead within map limits");
	}

	// 6. FpsShot INI parser (free absolute, free base-relative, unit, off, malformed).
	{
		FpsShotSpec s;
		Check(FpsShot_Parse("40:free:base+4:base-3:120:45:-8:72", s)
			&& s.Frame == 40 && s.Kind == FpsShotKind::FreeRoam
			&& s.RelBaseX && s.CellX == 4 && s.RelBaseY && s.CellY == -3
			&& Near(s.HeightAglLeptons, 120.0) && Near(s.YawDeg, 45.0) && Near(s.PitchDeg, -8.0)
			&& s.HasFov && Near(s.FovDeg, 72.0),
			"FpsShot_Parse handles base-relative free shot with optional FOV");

		Check(FpsShot_Parse("70:free:52:48:320:-135:-18", s)
			&& s.Frame == 70 && s.Kind == FpsShotKind::FreeRoam
			&& !s.RelBaseX && s.CellX == 52 && !s.RelBaseY && s.CellY == 48
			&& !s.HasFov && Near(s.YawDeg, -135.0) && Near(s.PitchDeg, -18.0),
			"FpsShot_Parse handles absolute cell free shot");

		Check(FpsShot_Parse("100:unit:15:-5:75", s)
			&& s.Frame == 100 && s.Kind == FpsShotKind::UnitPov
			&& Near(s.YawDeg, 15.0) && Near(s.PitchDeg, -5.0) && s.HasFov && Near(s.FovDeg, 75.0),
			"FpsShot_Parse handles unit POV shot with yaw/pitch offset and FOV");

		Check(FpsShot_Parse("100:unit", s)
			&& s.Frame == 100 && s.Kind == FpsShotKind::UnitPov && !s.HasFov,
			"FpsShot_Parse handles bare unit POV shot");

		Check(FpsShot_Parse("130:off", s)
			&& s.Frame == 130 && s.Kind == FpsShotKind::Off,
			"FpsShot_Parse handles off (return to isometric) shot");

		Check(FpsShot_Parse("35:toggle", s)
			&& s.Frame == 35 && s.Kind == FpsShotKind::Toggle,
			"FpsShot_Parse handles toggle shot");

		Check(!FpsShot_Parse("", s)
			&& !FpsShot_Parse("-5:off", s)
			&& !FpsShot_Parse("40:free:10:20", s)
			&& !FpsShot_Parse("40:unknown", s)
			&& !FpsShot_Parse("40:free:base*2:10:110:0:0", s),
			"FpsShot_Parse rejects empty, negative frame, truncated, and malformed specs");
	}

	// 7. Developer toggle: default off, strict [Debug] Developer + [Developer] FpsView gating,
	//    SUN.INI persistence round-trip, and auto-exit when disabled while active.
	{
		static_assert(std::is_trivially_copyable_v<DevOptionsType>);

		DevOptionsType defaults;
		Check(!defaults.Enabled && !defaults.FpsView,
			"DevOptionsType defaults keep Developer and FpsView disabled");

		Check(!Dev_Fps_View_Active(false, false)
			&& !Dev_Fps_View_Active(false, true)
			&& !Dev_Fps_View_Active(true, false)
			&& Dev_Fps_View_Active(true, true),
			"Dev_Fps_View_Active requires both Developer=yes and FpsView=yes");

		Check(FpsCamera_Feature_Allowed(true, true, true, true, false, true, false, false)
			&& !FpsCamera_Feature_Allowed(false, true, true, true, false, true, false, false)
			&& !FpsCamera_Feature_Allowed(true, false, true, true, false, true, false, false)
			&& !FpsCamera_Feature_Allowed(true, true, false, true, false, true, false, false)
			&& !FpsCamera_Feature_Allowed(true, true, true, true, false, true, true, false)
			&& !FpsCamera_Feature_Allowed(true, true, true, true, false, true, false, true),
			"FpsCamera_Feature_Allowed blocks FPS when dev toggle, match state, dialog, or LivePlay disallows it");

		// Empty INI: both off, Save does not create [Developer].
		{
			INIClass ini;
			DevOptions = DevOptionsType();
			DevOptions.Load(ini);
			Check(!DevOptions.Enabled && !DevOptions.FpsView && !Dev_Fps_View_Enabled() && !StubStatsOverlay,
				"empty SUN.INI loads Developer=no and FpsView=no");

			INIClass out_ini;
			DevOptions.Save(out_ini);
			std::string const saved = Save_Ini_Text(out_ini);
			Check(saved.find("[Developer]") == std::string::npos && saved.find("FpsView") == std::string::npos,
				"DevOptionsType::Save omits [Developer] when Developer=no");
		}

		// [Debug] Developer=no with [Developer] FpsView=yes stays disabled.
		{
			INIClass ini;
			Load_Ini_Text(ini, "[Debug]\nDeveloper=no\n[Developer]\nFpsView=yes\n");
			DevOptions.Load(ini);
			Check(!DevOptions.Enabled && DevOptions.FpsView && !Dev_Fps_View_Enabled(),
				"Developer=no keeps Dev_Fps_View_Enabled false even if [Developer] FpsView=yes");
		}

		// [Debug] Developer=yes alone keeps FpsView off by default.
		{
			INIClass ini;
			Load_Ini_Text(ini, "[Debug]\nDeveloper=yes\n");
			DevOptions.Load(ini);
			Check(DevOptions.Enabled && !DevOptions.FpsView && !Dev_Fps_View_Enabled(),
				"Developer=yes without [Developer] FpsView keeps FPS view off by default");
		}

		// Round-trip: [Debug] Developer=yes + [Developer] FpsView=yes -> Save -> reload.
		{
			INIClass ini;
			Load_Ini_Text(ini, "[Debug]\nDeveloper=yes\n[Developer]\nFpsView=yes\n");
			DevOptions.Load(ini);
			Check(DevOptions.Enabled && DevOptions.FpsView && Dev_Fps_View_Enabled(),
				"Developer=yes + [Developer] FpsView=yes enables FPS view");

			INIClass saved_ini;
			saved_ini.Put_Bool("Debug", "Developer", true);
			DevOptions.Save(saved_ini);
			std::string const text = Save_Ini_Text(saved_ini);
			Check(text.find("FpsView=yes") != std::string::npos,
				"DevOptionsType::Save writes FpsView=yes under [Developer]");

			INIClass reloaded_ini;
			Load_Ini_Text(reloaded_ini, text.c_str());
			DevOptions = DevOptionsType();
			DevOptions.Load(reloaded_ini);
			Check(DevOptions.Enabled && DevOptions.FpsView && Dev_Fps_View_Enabled(),
				"DevOptionsType Load/Save round-trip preserves FpsView=yes");

			// Toggling off while active exits FPS view immediately via Dev_Apply_Fps_View.
			StubFpsActive = true;
			StubFpsExitCount = 0;
			Dev_Apply_Fps_View();
			Check(StubFpsActive && StubFpsExitCount == 0,
				"Dev_Apply_Fps_View keeps active FPS view while enabled");

			DevOptions.FpsView = false;
			Dev_Apply_Fps_View();
			Check(!StubFpsActive && StubFpsExitCount == 1,
				"turning DevOptions.FpsView off auto-exits active FPS view immediately");

			// Reloading INI with Developer=no also auto-exits active FPS view.
			DevOptions.FpsView = true;
			StubFpsActive = true;
			StubFpsExitCount = 0;
			INIClass off_ini;
			Load_Ini_Text(off_ini, "[Debug]\nDeveloper=no\n[Developer]\nFpsView=yes\n");
			DevOptions.Load(off_ini);
			Check(!StubFpsActive && StubFpsExitCount == 1 && !Dev_Fps_View_Enabled(),
				"reloading INI with Developer=no auto-exits active FPS view");
		}
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
