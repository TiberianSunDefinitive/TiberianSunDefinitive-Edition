/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "fpscamera.h"

#include "_command.h"
#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "_xmouse.h"
#include "aircraft.h"
#include "building.h"
#include "cell.h"
#include "command.h"
#include "compositedirty.h"
#include "conquer.h"
#include "data.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "gametime.h"
#include "globals.h"
#include "gputerrain.h"
#include "gscreen.h"
#include "house.h"
#include "ilocos.h"
#include "infantry.h"
#include "keyboard.h"
#include "language/language.h"
#include "liveplay.h"
#include "misc.h"
#include "observerview.h"
#include "observerzoom.h"
#include "overlayhost.h"
#include "renderinterp.h"
#include "scenario.h"
#include "session.h"
#include "spawner.h"
#include "tactical.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"
#include "vehicle3d.h"
#include "win.h"
#include "wincursor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>


namespace
{
	FpsViewState _State;
	double _FreeHeightAgl = FpsEyeHeight::FREE_ROAM_DEFAULT;
	float _PovYawOffset = 0.0f;
	float _PovPitchOffset = -4.0f * FpsCoord::DEG_TO_RAD_F;
	bool _Dragging = false;
	bool _DragRightButton = true;
	int _DragLastX = 0;
	int _DragLastY = 0;
	bool _BenchOverride = false;
	bool _CursorHidden = false;
	unsigned int _LastTickMs = 0;
	bool _Ticked = false;

	constexpr float MOUSE_LOOK_SENSITIVITY = 0.0045f;	// Radians per game pixel of drag.
	constexpr float WHEEL_FOV_STEP_DEG = 3.0f;
	constexpr float KEY_FOV_STEP_DEG = 4.0f;


	bool Fps_Allowed(void)
	{
		return(FpsCamera_Feature_Allowed(
			DevOptions.Enabled,
			DevOptions.FpsView,
			ScenarioActive,
			GameActive,
			Debug_Map,
			TacticalMap != nullptr,
			SpecialDialog != SDLG_NONE,
			LivePlay::Active()));
	}


	void Set_Cursor_Hidden(bool hide)
	{
		if (Spawner_Background()) {
			_CursorHidden = false;
			return;
		}
		if (_CursorHidden == hide) {
			return;
		}
		_CursorHidden = hide;
		Win_Cursor_Set_Visible(!hide);
	}


	void Release_Drag(void)
	{
		if (!_Dragging) {
			return;
		}
		_Dragging = false;
		if (!Spawner_Background() && MainWindow != NULL && GetCapture() == MainWindow) {
			ReleaseCapture();
		}
		Set_Cursor_Hidden(false);
	}


	double Sample_Ground_Leptons(double lx, double ly, double ref_eye_z, bool check_bridge)
	{
		Coord const c(static_cast<int>(std::lround(lx)), static_cast<int>(std::lround(ly)), 0);
		if (!Map.In_Radar(c)) {
			return(0.0);
		}
		double ground = static_cast<double>(Map.Get_Height_GL(c));
		if (GpuTerrain_Soft_Mesh_Active()) {
			ground += static_cast<double>(GpuTerrain_Soft_Delta_Levels(c.X, c.Y)) * FpsCoord::LEVEL_LEPTONS;
		}
		if (check_bridge) {
			CellClass const & cell = Map[c.As_Cell()];
			if (cell.IsBridgeDeck) {
				double const deck = static_cast<double>(cell.Height) * FpsCoord::LEVEL_LEPTONS
					+ static_cast<double>(cell.Bridge_Height_Leptons(c));
				if (ref_eye_z >= deck - 100.0) {
					ground = std::max(ground, deck);
				}
			}
		}
		return(ground);
	}


	bool Is_Attachable(ObjectClass const * obj)
	{
		if (obj == nullptr || !obj->IsActive || obj->IsInLimbo || obj->Strength <= 0 || !obj->Is_Techno()) {
			return(false);
		}
		TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
		if (tech->TClass == nullptr) {
			return(false);
		}
		if (tech->Visual_Character() == VISUAL_HIDDEN && (PlayerPtr == nullptr || tech->House != PlayerPtr)) {
			return(false);
		}
		return(true);
	}


	TechnoClass const * Find_Techno_By_ID(int id)
	{
		if (id < 0) {
			return(nullptr);
		}
		for (int i = 0; i < Technos.Count(); ++i) {
			TechnoClass const * tech = Technos[i];
			if (tech != nullptr && tech->ID == id && Is_Attachable(tech)) {
				return(tech);
			}
		}
		return(nullptr);
	}


	TechnoClass const * Pick_Initial_Unit(void)
	{
		TechnoClass const * fallback = nullptr;
		for (int i = 0; i < CurrentObject.Count(); ++i) {
			ObjectClass const * obj = CurrentObject[i];
			if (!Is_Attachable(obj)) {
				continue;
			}
			TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
			if (tech->Is_Foot()) {
				return(tech);
			}
			if (fallback == nullptr) {
				fallback = tech;
			}
		}
		if (fallback != nullptr) {
			return(fallback);
		}
		if (Observer_View_Spectating()) {
			return(Find_Techno_By_ID(Observer_Inspected_ID()));
		}
		return(nullptr);
	}


	TechnoClass const * Pick_Any_Unit(bool bench_mode)
	{
		if (TechnoClass const * selected = Pick_Initial_Unit()) {
			return(selected);
		}
		HouseClass const * preferred = Observer_View_Spectating() ? Observer_View_House() : PlayerPtr;
		auto scan_units = [&](HouseClass const * house, bool combat_only) -> TechnoClass const * {
			for (int i = 0; i < Units.Count(); ++i) {
				UnitClass const * u = Units[i];
				if (!Is_Attachable(u)) {
					continue;
				}
				if (house != nullptr && u->House != house) {
					continue;
				}
				if (combat_only && u->Class != nullptr && u->Class->IsToHarvest) {
					continue;
				}
				return(u);
			}
			return(nullptr);
		};
		auto scan_infantry = [&](HouseClass const * house) -> TechnoClass const * {
			for (int i = 0; i < Infantry.Count(); ++i) {
				InfantryClass const * inf = Infantry[i];
				if (Is_Attachable(inf) && (house == nullptr || inf->House == house)) {
					return(inf);
				}
			}
			return(nullptr);
		};
		auto scan_aircraft = [&](HouseClass const * house) -> TechnoClass const * {
			for (int i = 0; i < Aircraft.Count(); ++i) {
				AircraftClass const * air = Aircraft[i];
				if (Is_Attachable(air) && (house == nullptr || air->House == house)) {
					return(air);
				}
			}
			return(nullptr);
		};

		if (preferred != nullptr) {
			if (TechnoClass const * t = scan_units(preferred, true)) return(t);
			if (TechnoClass const * t = scan_units(preferred, false)) return(t);
			if (TechnoClass const * t = scan_infantry(preferred)) return(t);
			if (TechnoClass const * t = scan_aircraft(preferred)) return(t);
		}
		if (bench_mode || Observer_View_Spectating() || preferred == nullptr) {
			if (TechnoClass const * t = scan_units(nullptr, true)) return(t);
			if (TechnoClass const * t = scan_units(nullptr, false)) return(t);
			if (TechnoClass const * t = scan_infantry(nullptr)) return(t);
			if (TechnoClass const * t = scan_aircraft(nullptr)) return(t);
		}
		return(nullptr);
	}


	void Cycle_Attached_Unit(int delta)
	{
		std::vector<int> ids;
		if (CurrentObject.Count() > 1) {
			for (int i = 0; i < CurrentObject.Count(); ++i) {
				if (Is_Attachable(CurrentObject[i])) {
					ids.push_back(CurrentObject[i]->ID);
				}
			}
		}
		if (ids.empty()) {
			HouseClass const * house = Observer_View_Spectating() ? Observer_View_House() : PlayerPtr;
			auto gather = [&](HouseClass const * filter) {
				for (int i = 0; i < Units.Count(); ++i) {
					if (Is_Attachable(Units[i]) && (filter == nullptr || Units[i]->House == filter)) {
						ids.push_back(Units[i]->ID);
					}
				}
				for (int i = 0; i < Infantry.Count(); ++i) {
					if (Is_Attachable(Infantry[i]) && (filter == nullptr || Infantry[i]->House == filter)) {
						ids.push_back(Infantry[i]->ID);
					}
				}
				for (int i = 0; i < Aircraft.Count(); ++i) {
					if (Is_Attachable(Aircraft[i]) && (filter == nullptr || Aircraft[i]->House == filter)) {
						ids.push_back(Aircraft[i]->ID);
					}
				}
			};
			gather(house);
			if (ids.empty() && house != nullptr && Observer_View_Spectating()) {
				gather(nullptr);
			}
		}
		if (ids.empty()) {
			return;
		}
		int cur = -1;
		for (int i = 0; i < static_cast<int>(ids.size()); ++i) {
			if (ids[i] == _State.AttachedObjectId) {
				cur = i;
				break;
			}
		}
		int const count = static_cast<int>(ids.size());
		int next = (cur < 0) ? 0 : (cur + delta) % count;
		if (next < 0) {
			next += count;
		}
		_State.Mode = FpsCameraMode::UnitPov;
		_State.AttachedObjectId = ids[next];
		_PovYawOffset = 0.0f;
		_PovPitchOffset = -4.0f * FpsCoord::DEG_TO_RAD_F;
		_BenchOverride = false;
	}


	FpsEyeHeight::UnitKind Classify_Unit(TechnoClass const * tech)
	{
		if (tech == nullptr) {
			return(FpsEyeHeight::UnitKind::VehicleStandard);
		}
		switch (tech->RTTI) {
			case RTTI_INFANTRY: {
				InfantryClass const * inf = static_cast<InfantryClass const *>(tech);
				if (inf->Doing == DO_PRONE || inf->Doing == DO_CRAWL || inf->Doing == DO_FIRE_PRONE) {
					return(FpsEyeHeight::UnitKind::InfantryProne);
				}
				return(FpsEyeHeight::UnitKind::InfantryStand);
			}
			case RTTI_UNIT: {
				UnitClass const * u = static_cast<UnitClass const *>(tech);
				if (u->Class != nullptr) {
					char const * gname = u->Class->Graphic_Name();
					if (u->Class->Locomotor == CLSID_MechLocomotion
						|| (gname != nullptr && (Vehicle3D::Is_Mammoth(gname) || Vehicle3D::Is_Defender(gname)))) {
						return(FpsEyeHeight::UnitKind::VehicleWalker);
					}
				}
				return(FpsEyeHeight::UnitKind::VehicleStandard);
			}
			case RTTI_AIRCRAFT:
				return(FpsEyeHeight::UnitKind::Aircraft);
			case RTTI_BUILDING:
				return(FpsEyeHeight::UnitKind::Building);
			default:
				return(FpsEyeHeight::UnitKind::VehicleStandard);
		}
	}


	void Format_Status(TechnoClass const * tech)
	{
		if (_State.Mode == FpsCameraMode::UnitPov && tech != nullptr) {
			char const * name = tech->Full_Name();
			if (name == nullptr || name[0] == '\0') {
				name = "UNIT";
			}
			std::snprintf(_State.StatusText, sizeof(_State.StatusText),
				"FPS POV: %.24s  |  RMB Look  [ ] Unit  TAB Free  ESC Exit", name);
		} else {
			std::snprintf(_State.StatusText, sizeof(_State.StatusText),
				"FPS FREE-ROAM  |  WASD Move  Space/C Alt  RMB Look  TAB Unit  ESC Exit");
		}
	}


	void Update_Unit_Pov(float dt)
	{
		TechnoClass const * tech = Find_Techno_By_ID(_State.AttachedObjectId);
		if (tech == nullptr) {
			// Unit destroyed or left the map: fall back cleanly to FreeRoam at the last eye position.
			double const ground = Sample_Ground_Leptons(_State.EyeLepton[0], _State.EyeLepton[1], _State.EyeLepton[2], true);
			_FreeHeightAgl = std::clamp(_State.EyeLepton[2] - ground, FpsEyeHeight::FREE_ROAM_MIN_AGL, FpsEyeHeight::FREE_ROAM_MAX_AGL);
			_State.Mode = FpsCameraMode::FreeRoam;
			_State.HideObject = nullptr;
			_State.AttachedObjectId = -1;
			_State.RollRad = 0.0f;
			Format_Status(nullptr);
			FpsCamera_Refresh_Derived(_State);
			return;
		}

		if (!_BenchOverride && GameInFocus && !Spawner_Background() && !Spawner_Frame_Checksum() && !Overlay_Is_Active() && Keyboard != nullptr) {
			float yaw_turn = 0.0f;
			float pitch_turn = 0.0f;
			if (Keyboard->Down(KN_RIGHT) || Keyboard->Down(KN_E)) yaw_turn += 1.0f;
			if (Keyboard->Down(KN_LEFT) || Keyboard->Down(KN_Q)) yaw_turn -= 1.0f;
			if (Keyboard->Down(KN_UP)) pitch_turn += 1.0f;
			if (Keyboard->Down(KN_DOWN)) pitch_turn -= 1.0f;
			_PovYawOffset = FpsCamera_Wrap_Angle(_PovYawOffset + yaw_turn * 1.85f * dt);
			_PovPitchOffset = FpsCamera_Clamp_Pitch(_PovPitchOffset + pitch_turn * 1.45f * dt);
		}

		Coord coord = tech->Center_Coord();
		unsigned short body16 = static_cast<unsigned short>(tech->PrimaryFacing.Current().As_Int());
		unsigned short turret16 = static_cast<unsigned short>(tech->Turret_Facing().As_Int());
		bool const lerped = RenderInterp::Lerp(tech, coord, &body16, &turret16);
		if (!lerped) {
			coord = tech->Center_Coord();
		}

		if (!tech->IsOnBridge && tech->HeightAGL <= 0 && GpuTerrain_Soft_Mesh_Active()) {
			coord.Z += static_cast<int>(std::lround(GpuTerrain_Soft_Delta_Levels(coord.X, coord.Y) * LEVEL_LEPTON_H));
		}

		FpsEyeHeight::UnitKind const kind = Classify_Unit(tech);
		unsigned short const aim16 = tech->Is_Turret_Equipped() ? turret16 : body16;
		float const base_yaw = FpsCamera_Facing16_To_YawRad(aim16);

		float base_pitch = 0.0f;
		float base_roll = 0.0f;
		if (tech->RTTI == RTTI_AIRCRAFT) {
			float fp = 0.0f;
			float fr = 0.0f;
			float fbob = 0.0f;
			if (RenderInterp::Flight_Pose(tech, fp, fr, fbob)) {
				base_pitch = -fp * 0.5f;
				base_roll = fr * 0.5f;
			}
		}

		double eye_x = static_cast<double>(coord.X);
		double eye_y = static_cast<double>(coord.Y);
		double const fwd_lep = FpsEyeHeight::Forward_Offset(kind);
		if (fwd_lep > 0.0) {
			double const fwd_mesh = fwd_lep * FpsCoord::LEPTON_TO_MESH;
			double dlep[3] = {};
			FpsCoord::World_To_Lepton(
				static_cast<float>(std::sin(base_yaw) * fwd_mesh),
				static_cast<float>(std::cos(base_yaw) * fwd_mesh),
				0.0f,
				dlep);
			eye_x += dlep[0];
			eye_y += dlep[1];
		}

		_State.EyeLepton[0] = eye_x;
		_State.EyeLepton[1] = eye_y;
		_State.EyeLepton[2] = static_cast<double>(coord.Z) + FpsEyeHeight::Offset_Z(kind);
		_State.YawRad = FpsCamera_Wrap_Angle(base_yaw + _PovYawOffset);
		_State.PitchRad = FpsCamera_Clamp_Pitch(base_pitch + _PovPitchOffset);
		_State.RollRad = base_roll;
		_State.HideObject = static_cast<void const *>(tech);
		Format_Status(tech);
		FpsCamera_Refresh_Derived(_State);
	}


	void Update_Free_Roam(float dt)
	{
		if (!_BenchOverride && GameInFocus && !Spawner_Background() && !Spawner_Frame_Checksum() && !Overlay_Is_Active() && Keyboard != nullptr) {
			FpsMoveInput move;
			if (Keyboard->Down(KN_W)) move.Forward += 1.0f;
			if (Keyboard->Down(KN_S)) move.Forward -= 1.0f;
			if (Keyboard->Down(KN_D)) move.Strafe += 1.0f;
			if (Keyboard->Down(KN_A)) move.Strafe -= 1.0f;
			if (Keyboard->Down(KN_SPACE) || Keyboard->Down(KN_PGUP)) move.Vertical += 1.0f;
			if (Keyboard->Down(KN_C) || Keyboard->Down(KN_PGDN)) move.Vertical -= 1.0f;
			if (Keyboard->Down(KN_RIGHT) || Keyboard->Down(KN_E)) move.TurnYaw += 1.0f;
			if (Keyboard->Down(KN_LEFT) || Keyboard->Down(KN_Q)) move.TurnYaw -= 1.0f;
			if (Keyboard->Down(KN_UP)) move.TurnPitch += 1.0f;
			if (Keyboard->Down(KN_DOWN)) move.TurnPitch -= 1.0f;
			move.Sprint = Keyboard->Down(KN_LSHIFT) != 0;
			move.Creep = Keyboard->Down(KN_LCTRL) != 0;

			double const old_x = _State.EyeLepton[0];
			double const old_y = _State.EyeLepton[1];
			FpsCamera_Integrate_Move(move, dt, _State.YawRad, _State.PitchRad, _State.EyeLepton, _FreeHeightAgl);

			Coord const next_c(static_cast<int>(std::lround(_State.EyeLepton[0])), static_cast<int>(std::lround(_State.EyeLepton[1])), 0);
			if (!Map.In_Radar(next_c)) {
				Coord const slide_x(static_cast<int>(std::lround(_State.EyeLepton[0])), static_cast<int>(std::lround(old_y)), 0);
				Coord const slide_y(static_cast<int>(std::lround(old_x)), static_cast<int>(std::lround(_State.EyeLepton[1])), 0);
				if (Map.In_Radar(slide_x)) {
					_State.EyeLepton[1] = old_y;
				} else if (Map.In_Radar(slide_y)) {
					_State.EyeLepton[0] = old_x;
				} else {
					_State.EyeLepton[0] = old_x;
					_State.EyeLepton[1] = old_y;
				}
			}
		}

		double const ground = Sample_Ground_Leptons(_State.EyeLepton[0], _State.EyeLepton[1], _State.EyeLepton[2], true);
		_State.EyeLepton[2] = ground + _FreeHeightAgl;
		_State.RollRad = 0.0f;
		_State.HideObject = nullptr;
		_State.AttachedObjectId = -1;
		Format_Status(nullptr);
		FpsCamera_Refresh_Derived(_State);
	}


	void Compute_Start_Ground_Point(double & out_lx, double & out_ly)
	{
		if (TacticalMap != nullptr) {
			Rect const full = Tactical_Screen_Rect();
			Point2D const mid(full.X + full.Width / 2, full.Y + full.Height / 2);
			Coord const center = TacticalMap->Pixel_To_Coord(Observer_Zoom_Screen_To_View(mid));
			if (Map.In_Radar(center)) {
				out_lx = static_cast<double>(center.X);
				out_ly = static_cast<double>(center.Y);
				return;
			}
		}
		if (TechnoClass const * fallback = Pick_Any_Unit(true)) {
			Coord const c = fallback->Center_Coord();
			out_lx = static_cast<double>(c.X);
			out_ly = static_cast<double>(c.Y);
			return;
		}
		out_lx = 32.0 * FpsCoord::CELL_LEPTONS;
		out_ly = 32.0 * FpsCoord::CELL_LEPTONS;
	}


	class ToggleFpsViewCommandClass : public CommandClass
	{
		public:
			virtual char const * Get_Unique_Name(void) const override {
				return("ToggleFpsView");
			}
			virtual char const * Get_Display_Name(void) const override {
				return("Toggle FPS View");
			}
			virtual char const * Get_Category(void) const override {
				return(Fetch_String(TXT_INTERFACE));
			}
			virtual char const * Get_Description(void) const override {
				return("Switches between isometric view and experimental first-person perspective view (Developer option).");
			}
			virtual void Execute(void) const override {
				FpsCamera::Toggle();
			}
	};
}


namespace FpsCamera
{
	bool Active(void)
	{
		return(_State.Active);
	}


	FpsViewState const & State(void)
	{
		return(_State);
	}


	FpsCameraMode Mode(void)
	{
		return(_State.Mode);
	}


	void Enter_Free_Roam(void)
	{
		if (!Fps_Allowed()) {
			return;
		}
		bool const was_active = _State.Active;
		if (!was_active) {
			Map.Abort_Drag_Select();
			double lx = 0.0;
			double ly = 0.0;
			Compute_Start_Ground_Point(lx, ly);
			_FreeHeightAgl = FpsEyeHeight::FREE_ROAM_DEFAULT;
			double const ground = Sample_Ground_Leptons(lx, ly, 0.0, false);
			_State.EyeLepton[0] = lx;
			_State.EyeLepton[1] = ly;
			_State.EyeLepton[2] = ground + _FreeHeightAgl;
			_State.YawRad = 0.0f;
			_State.PitchRad = -8.0f * FpsCoord::DEG_TO_RAD_F;
			_State.FovYDeg = FPS_DEFAULT_FOV_DEG;
			_State.NearZ = FPS_DEFAULT_NEAR_Z;
			_State.FarZ = FPS_DEFAULT_FAR_Z;
		} else {
			double const ground = Sample_Ground_Leptons(_State.EyeLepton[0], _State.EyeLepton[1], _State.EyeLepton[2], true);
			_FreeHeightAgl = std::clamp(_State.EyeLepton[2] - ground, FpsEyeHeight::FREE_ROAM_MIN_AGL, FpsEyeHeight::FREE_ROAM_MAX_AGL);
		}
		_State.Active = true;
		_State.Mode = FpsCameraMode::FreeRoam;
		_State.HideObject = nullptr;
		_State.AttachedObjectId = -1;
		_State.RollRad = 0.0f;
		_State.ShowReticle = true;
		_BenchOverride = false;
		_Ticked = false;
		Format_Status(nullptr);
		FpsCamera_Refresh_Derived(_State);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
	}


	bool Enter_Unit_Pov(void)
	{
		if (!Fps_Allowed()) {
			return(false);
		}
		TechnoClass const * tech = Pick_Initial_Unit();
		if (tech == nullptr && _State.Active) {
			tech = Pick_Any_Unit(false);
		}
		if (tech == nullptr) {
			return(false);
		}
		if (!_State.Active) {
			Map.Abort_Drag_Select();
			_State.FovYDeg = FPS_DEFAULT_FOV_DEG;
			_State.NearZ = FPS_DEFAULT_NEAR_Z;
			_State.FarZ = FPS_DEFAULT_FAR_Z;
		}
		_State.Active = true;
		_State.Mode = FpsCameraMode::UnitPov;
		_State.AttachedObjectId = tech->ID;
		_State.ShowReticle = true;
		_PovYawOffset = 0.0f;
		_PovPitchOffset = -4.0f * FpsCoord::DEG_TO_RAD_F;
		_BenchOverride = false;
		_Ticked = false;
		Update_Unit_Pov(0.0f);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(true);
	}


	void Exit(void)
	{
		Release_Drag();
		Set_Cursor_Hidden(false);
		bool const was_active = _State.Active;
		_State.Active = false;
		_State.Mode = FpsCameraMode::Off;
		_State.HideObject = nullptr;
		_State.AttachedObjectId = -1;
		_State.RollRad = 0.0f;
		_State.StatusText[0] = '\0';
		_BenchOverride = false;
		_Ticked = false;
		if (was_active && ScenarioActive) {
			CompositeDirty_Reset();
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
		}
	}


	void Toggle(void)
	{
		if (_State.Active) {
			Exit();
			return;
		}
		if (!Fps_Allowed()) {
			return;
		}
		if (Pick_Initial_Unit() != nullptr) {
			Enter_Unit_Pov();
		} else {
			Enter_Free_Roam();
		}
	}


	void Reset(void)
	{
		Release_Drag();
		Set_Cursor_Hidden(false);
		_State = FpsViewState();
		_FreeHeightAgl = FpsEyeHeight::FREE_ROAM_DEFAULT;
		_PovYawOffset = 0.0f;
		_PovPitchOffset = -4.0f * FpsCoord::DEG_TO_RAD_F;
		_BenchOverride = false;
		_Ticked = false;
	}


	void Update(void)
	{
		if (!_State.Active) {
			return;
		}
		if (!Fps_Allowed()) {
			Exit();
			return;
		}

		unsigned int const now_ms = Get_Game_Time();
		float const dt = _Ticked
			? std::clamp(static_cast<float>(now_ms - _LastTickMs) * 0.001f, 0.0f, 0.05f)
			: 0.0f;
		_LastTickMs = now_ms;
		_Ticked = true;

		if (_State.Mode == FpsCameraMode::UnitPov) {
			Update_Unit_Pov(dt);
		} else {
			Update_Free_Roam(dt);
		}
	}


	bool Handle_Key(int key)
	{
		if (!_State.Active) {
			return(false);
		}
		if (!Dev_Fps_View_Enabled()) {
			Exit();
			return(false);
		}
		if (key == KN_NONE) {
			return(false);
		}
		// Ignore key release events cleanly so they do not fall through to RTS hotkeys.
		if ((key & KN_RLSE_BIT) != 0) {
			return(true);
		}

		// Keep player screenshots & clip capture hotkeys working while inside FPS view.
		if (ScreenCapture_Try_Hotkey(key)) {
			return(true);
		}

		// Check whether the pressed key is bound to ToggleFpsView (default KN_BACKSLASH).
		int const lookup = key & (0xFF | WWKEY_SHIFT_BIT | WWKEY_CTRL_BIT | WWKEY_ALT_BIT);
		if (lookup != KN_NONE && HotkeyCommands.Is_Present(lookup)) {
			CommandClass const * cmd = HotkeyCommands[lookup];
			if (cmd != nullptr && std::strcmp(cmd->Get_Unique_Name(), "ToggleFpsView") == 0) {
				Exit();
				return(true);
			}
		}

		KeyNumType const plain = static_cast<KeyNumType>(key & ~(WWKEY_SHIFT_BIT | WWKEY_ALT_BIT | WWKEY_CTRL_BIT | WWKEY_VK_BIT));
		if (plain == KN_ESC || plain == KN_BACKSLASH) {
			Exit();
			return(true);
		}

		if (plain == KN_TAB) {
			if (_State.Mode == FpsCameraMode::UnitPov) {
				Enter_Free_Roam();
			} else if (!Enter_Unit_Pov()) {
				Cycle_Attached_Unit(1);
			}
			return(true);
		}

		if (plain == KN_LBRACKET) {
			Cycle_Attached_Unit(-1);
			return(true);
		}

		if (plain == KN_RBRACKET) {
			Cycle_Attached_Unit(1);
			return(true);
		}

		if (plain == KN_R) {
			if (_State.Mode == FpsCameraMode::UnitPov) {
				_PovYawOffset = 0.0f;
				_PovPitchOffset = -4.0f * FpsCoord::DEG_TO_RAD_F;
			} else {
				_State.PitchRad = -6.0f * FpsCoord::DEG_TO_RAD_F;
				_FreeHeightAgl = FpsEyeHeight::FREE_ROAM_DEFAULT;
			}
			return(true);
		}

		if (plain == KN_EQUAL || plain == KN_KEYPAD_PLUS) {
			_State.FovYDeg = FpsCamera_Clamp_Fov(_State.FovYDeg - KEY_FOV_STEP_DEG);
			return(true);
		}

		if (plain == KN_MINUS || plain == KN_KEYPAD_MINUS) {
			_State.FovYDeg = FpsCamera_Clamp_Fov(_State.FovYDeg + KEY_FOV_STEP_DEG);
			return(true);
		}

		// Consume movement/look keys and plain tactical keys so RTS commands cannot fire unseen.
		return(true);
	}


	bool Handle_Mouse_Message(unsigned message, int x, int y, int wheel_delta)
	{
		if (!_State.Active) {
			return(false);
		}
		if (Spawner_Background() || Spawner_Frame_Checksum()) {
			return(true);
		}

		switch (message) {
			case WM_RBUTTONDOWN:
			case WM_LBUTTONDOWN:
				if (!_Dragging) {
					_Dragging = true;
					_DragRightButton = (message == WM_RBUTTONDOWN);
					_DragLastX = x;
					_DragLastY = y;
					if (MainWindow != NULL) {
						SetCapture(MainWindow);
					}
					Set_Cursor_Hidden(true);
				}
				return(true);

			case WM_MOUSEMOVE:
				if (_Dragging) {
					int const dx = x - _DragLastX;
					int const dy = y - _DragLastY;
					_DragLastX = x;
					_DragLastY = y;
					if (dx != 0 || dy != 0) {
						float const dyaw = static_cast<float>(dx) * MOUSE_LOOK_SENSITIVITY;
						float const dpitch = static_cast<float>(-dy) * MOUSE_LOOK_SENSITIVITY;
						if (_State.Mode == FpsCameraMode::UnitPov) {
							_PovYawOffset = FpsCamera_Wrap_Angle(_PovYawOffset + dyaw);
							_PovPitchOffset = FpsCamera_Clamp_Pitch(_PovPitchOffset + dpitch);
						} else {
							_State.YawRad = FpsCamera_Wrap_Angle(_State.YawRad + dyaw);
							_State.PitchRad = FpsCamera_Clamp_Pitch(_State.PitchRad + dpitch);
						}
					}
				}
				return(true);

			case WM_RBUTTONUP:
				if (_Dragging && _DragRightButton) {
					Release_Drag();
				}
				return(true);

			case WM_LBUTTONUP:
				if (_Dragging && !_DragRightButton) {
					Release_Drag();
				}
				return(true);

			case WM_MOUSEWHEEL:
				if (wheel_delta != 0) {
					float const notches = static_cast<float>(wheel_delta) / 120.0f;
					_State.FovYDeg = FpsCamera_Clamp_Fov(_State.FovYDeg - notches * WHEEL_FOV_STEP_DEG);
				}
				return(true);

			default:
				return(false);
		}
	}


	void Handle_Capture_Lost(void)
	{
		Release_Drag();
	}


	void On_Focus_Loss(void)
	{
		Release_Drag();
		Set_Cursor_Hidden(false);
	}


	bool Bench_Set_Free_Pose(double lx, double ly, double height_agl_leptons, float yaw_deg, float pitch_deg, float fov_deg)
	{
		if (!Dev_Fps_View_Enabled()) {
			if (_State.Active) {
				Exit();
			}
			return(false);
		}
		if (!ScenarioActive || TacticalMap == nullptr) {
			return(false);
		}
		Release_Drag();
		_FreeHeightAgl = std::clamp(height_agl_leptons, FpsEyeHeight::FREE_ROAM_MIN_AGL, FpsEyeHeight::FREE_ROAM_MAX_AGL);
		double const ground = Sample_Ground_Leptons(lx, ly, 0.0, false);
		_State.Active = true;
		_State.Mode = FpsCameraMode::FreeRoam;
		_State.EyeLepton[0] = lx;
		_State.EyeLepton[1] = ly;
		_State.EyeLepton[2] = ground + _FreeHeightAgl;
		_State.YawRad = FpsCamera_Wrap_Angle(yaw_deg * FpsCoord::DEG_TO_RAD_F);
		_State.PitchRad = FpsCamera_Clamp_Pitch(pitch_deg * FpsCoord::DEG_TO_RAD_F);
		_State.RollRad = 0.0f;
		_State.FovYDeg = (fov_deg > 0.0f) ? FpsCamera_Clamp_Fov(fov_deg) : FPS_DEFAULT_FOV_DEG;
		_State.NearZ = FPS_DEFAULT_NEAR_Z;
		_State.FarZ = FPS_DEFAULT_FAR_Z;
		_State.HideObject = nullptr;
		_State.AttachedObjectId = -1;
		_State.ShowReticle = true;
		_BenchOverride = true;
		_Ticked = false;
		Format_Status(nullptr);
		FpsCamera_Refresh_Derived(_State);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(true);
	}


	bool Bench_Set_Unit_Pov(float yaw_offset_deg, float pitch_offset_deg, float fov_deg)
	{
		if (!Dev_Fps_View_Enabled()) {
			if (_State.Active) {
				Exit();
			}
			return(false);
		}
		if (!ScenarioActive || TacticalMap == nullptr) {
			return(false);
		}
		TechnoClass const * tech = Pick_Any_Unit(true);
		if (tech == nullptr) {
			return(false);
		}
		Release_Drag();
		_State.Active = true;
		_State.Mode = FpsCameraMode::UnitPov;
		_State.AttachedObjectId = tech->ID;
		_State.FovYDeg = (fov_deg > 0.0f) ? FpsCamera_Clamp_Fov(fov_deg) : FPS_DEFAULT_FOV_DEG;
		_State.NearZ = FPS_DEFAULT_NEAR_Z;
		_State.FarZ = FPS_DEFAULT_FAR_Z;
		_State.ShowReticle = true;
		_PovYawOffset = FpsCamera_Wrap_Angle(yaw_offset_deg * FpsCoord::DEG_TO_RAD_F);
		_PovPitchOffset = FpsCamera_Clamp_Pitch(pitch_offset_deg * FpsCoord::DEG_TO_RAD_F);
		_BenchOverride = true;
		_Ticked = false;
		Update_Unit_Pov(0.0f);
		Map.Flag_To_Redraw(GS_REDRAW_ALL);
		return(true);
	}


	void Bench_Exit(void)
	{
		Exit();
	}


	CommandClass const * Create_Toggle_Command(void)
	{
		return(new ToggleFpsViewCommandClass);
	}
}
