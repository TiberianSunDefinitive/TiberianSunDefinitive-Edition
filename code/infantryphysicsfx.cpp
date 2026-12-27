/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "infantryphysicsfx.h"

#include "_convert.h"
#include "_map.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "damagefx.h"
#include "draw.h"
#include "foot.h"
#include "globals.h"
#include "goptions.h"
#include "gpusprite.h"
#include "infantry.h"
#include "infantryphysics.h"
#include "infatype.h"
#include "ion.h"
#include "knockback.h"
#include "shapeset.h"
#include "tactical.h"
#include "techno.h"

#include <algorithm>
#include <cmath>

namespace
{
	constexpr int MAX_CORPSES = 128;
	constexpr int FLUNG_LIFE_FRAMES = 36;
	constexpr int REST_CORPSE_LIFE_FRAMES = 600;
	constexpr float GRAVITY_PX_Z = 5.5f;

	struct CorpseSlot
	{
		bool Active = false;
		int OwnerID = -1;
		ShapeSet const * Shape = nullptr;
		int ShapeNum = 0;
		int RestShapeNum = 0;
		int ShadowOffset = 0;
		ConvertClass * Converter = nullptr;
		int Brightness = 1000;
		bool IsOnBridge = false;
		bool UnderHull = false;
		bool IsCyborg = false;
		bool LeaveBody = true;
		bool Grounded = false;
		bool BledOnLand = false;
		bool Bounced = false;
		int Age = 0;
		int MaxAge = FLUNG_LIFE_FRAMES;
		int8_t SpinDir = 1;

		float X = 0.0f;
		float Y = 0.0f;
		float Z = 0.0f;
		float Vx = 0.0f;
		float Vy = 0.0f;
		float Vz = 0.0f;
		float Angle = 0.0f;
		float SpinRate = 0.0f;
	};

	CorpseSlot _Slots[MAX_CORPSES];
	int _NextSlot = 0;
	int _LastFrame = -1;

	void Build_Transform_Quad(float w, float h, float cx, float cy, float angle, float sx, float sy, float out_screen[8], float out_local[8])
	{
		float const cs = std::cos(angle);
		float const sn = std::sin(angle);
		float const corners_x[4] = { 0.0f, w, w, 0.0f };
		float const corners_y[4] = { 0.0f, 0.0f, h, h };
		for (int i = 0; i < 4; i++) {
			float const lx = (corners_x[i] - cx) * sx;
			float const ly = (corners_y[i] - cy) * sy;
			out_screen[i * 2 + 0] = cx + lx * cs - ly * sn;
			out_screen[i * 2 + 1] = cy + lx * sn + ly * cs;
			out_local[i * 2 + 0] = corners_x[i];
			out_local[i * 2 + 1] = corners_y[i];
		}
	}

	int Corpse_Ground_Z(float x, float y, bool on_bridge)
	{
		Coord const at(static_cast<int>(x), static_cast<int>(y), 0);
		Cell const c = at.As_Cell();
		if (!Map.In_Radar(c)) {
			return(0);
		}
		int gz = Map.Get_Height_GL(at);
		if (on_bridge && Map[c].IsUnderBridge) {
			gz += BRIDGE_LEPTON_HEIGHT;
		}
		return(gz);
	}
}

namespace InfantryPhysicsFX
{
	bool Apply_Live_Warp(TechnoClass const * techno, ShapeSet const * shapefile, int shapenum)
	{
		if (!GpuSprite_Skip_Cpu || !Options.InfantryRagdolls || LogicalSurface != CompositeSurface) {
			return(false);
		}
		if (techno == nullptr || techno->RTTI != RTTI_INFANTRY || shapefile == nullptr) {
			return(false);
		}
		FootClass const * foot = static_cast<FootClass const *>(techno);
		if (foot->Locomotion == nullptr) {
			return(false);
		}
		KnockbackLocomotionClass const * kb = dynamic_cast<KnockbackLocomotionClass const *>(foot->Locomotion.GetInterfacePtr());
		if (kb == nullptr) {
			return(false);
		}
		InfantryPhysics::KnockbackState const & s = kb->Get_State();
		if (s.Phase == InfantryPhysics::PHASE_DONE) {
			return(false);
		}
		Rect const image = shapefile->Get_Rect(shapenum);
		if (image.Width <= 0 || image.Height <= 0) {
			return(false);
		}

		float const w = static_cast<float>(image.Width);
		float const h = static_cast<float>(image.Height);
		float cx = w * 0.5f;
		float cy = h * 0.5f;
		float angle = 0.0f;
		float sx = 1.0f;
		float sy = 1.0f;

		if (s.Mode == InfantryPhysics::MODE_NUDGE) {
			float const t = std::clamp(static_cast<float>(s.Tick) / static_cast<float>(std::max(1, s.MaxTicks)), 0.0f, 1.0f);
			angle = static_cast<float>(s.SpinDir) * 0.12f * std::sin(t * 3.14159265f);
			cy = h;
		} else if (s.Phase == InfantryPhysics::PHASE_AIR) {
			angle = static_cast<float>(s.SpinDir) * (0.40f + std::min(s.Tick, 24) * 0.16f);
		} else {
			angle = static_cast<float>(s.SpinDir) * 1.18f;
			sy = 0.85f;
			cy = h * 0.72f;
		}

		float screen[8];
		float local[8];
		Build_Transform_Quad(w, h, cx, cy, angle, sx, sy, screen, local);
		GpuSprite_Set_Warp(screen, local);
		return(true);
	}

	int Compute_Rest_Shape(InfantryClass const & inf, ShapeSet const * shape, int fallback_shape)
	{
		InfantryTypeClass const * cls = inf.Shown_Class() != nullptr ? inf.Shown_Class() : inf.Class;
		if (cls == nullptr || shape == nullptr) {
			return(fallback_shape);
		}
		int const half_count = std::max(1, shape->Get_Count() / 2);
		int const slot = InfantryClass::HumanShape[DirType(inf.PrimaryFacing.Current()).As_Dir32()];
		static DoType const candidates[3] = { DO_GUN_DEATH, DO_EXPLOSION_DEATH, DO_PRONE };
		for (DoType dt : candidates) {
			DoInfoStruct const & ctrl = cls->DoControls[dt];
			if (ctrl.Count > 0) {
				int const frame = ctrl.Frame + (ctrl.Count - 1) + (ctrl.Jump > 0 ? slot * ctrl.Jump : 0);
				if (frame >= 0 && frame < half_count) {
					return(frame);
				}
			}
		}
		return(fallback_shape);
	}

	CorpseSnap Prepare_Corpse(InfantryClass const & inf)
	{
		CorpseSnap snap;
		if (!GpuSprite_Skip_Cpu || !Options.InfantryRagdolls) {
			return(snap);
		}
		ShapeSet const * shape = static_cast<ShapeSet const *>(inf.Get_Image_Data());
		ConvertClass * conv = inf.Object_Converter();
		if (shape == nullptr || conv == nullptr) {
			return(snap);
		}
		snap.OwnerID = inf.Fetch_ID();
		snap.Shape = shape;
		snap.ShapeNum = inf.Render_Shape_Number();
		snap.RestShapeNum = Compute_Rest_Shape(inf, shape, snap.ShapeNum);
		snap.ShadowOffset = shape->Get_Count() / 2;
		snap.Converter = conv;
		snap.Pos = inf.PositionCoord;
		Cell const tcell = inf.Get_Target_Cell();
		snap.Brightness = Map.In_Radar(tcell) ? Map[tcell].Display_Object_Brightness() : 1000;
		snap.IsOnBridge = inf.IsOnBridge;
		snap.IsDoggie = inf.Class != nullptr && inf.Class->IsDoggie;
		snap.IsCyborg = inf.Class != nullptr && inf.Class->IsCyborg;
		snap.Valid = true;
		return(snap);
	}

	void Spawn_Corpse(InfantryClass const & inf, int vx_q8, int vy_q8, int vz_q8, bool under_hull, bool leave_body)
	{
		if (!GpuSprite_Skip_Cpu || !Options.InfantryRagdolls) {
			return;
		}
		Spawn_Corpse(Prepare_Corpse(inf), vx_q8, vy_q8, vz_q8, under_hull, leave_body);
	}

	void Spawn_Corpse(CorpseSnap const & snap, int vx_q8, int vy_q8, int vz_q8, bool under_hull, bool leave_body)
	{
		if (!GpuSprite_Skip_Cpu || !Options.InfantryRagdolls || !snap.Valid || snap.Shape == nullptr || snap.Converter == nullptr) {
			return;
		}

		CorpseSlot & slot = _Slots[_NextSlot];
		_NextSlot = (_NextSlot + 1) % MAX_CORPSES;

		slot = CorpseSlot{};
		slot.Active = true;
		slot.OwnerID = snap.OwnerID;
		slot.Shape = snap.Shape;
		slot.ShapeNum = snap.ShapeNum;
		slot.RestShapeNum = snap.RestShapeNum;
		slot.ShadowOffset = snap.ShadowOffset;
		slot.Converter = snap.Converter;
		slot.Brightness = snap.Brightness;
		slot.IsOnBridge = snap.IsOnBridge;
		slot.UnderHull = under_hull;
		slot.IsCyborg = snap.IsCyborg;
		slot.LeaveBody = leave_body && !snap.IsCyborg;
		slot.MaxAge = slot.LeaveBody ? REST_CORPSE_LIFE_FRAMES : FLUNG_LIFE_FRAMES;
		slot.SpinDir = ((snap.OwnerID ^ snap.Pos.X) & 1) ? 1 : -1;

		slot.X = static_cast<float>(snap.Pos.X);
		slot.Y = static_cast<float>(snap.Pos.Y);
		slot.Z = static_cast<float>(snap.Pos.Z);
		if (under_hull) {
			slot.Vx = static_cast<float>(vx_q8) / static_cast<float>(InfantryPhysics::Q8) * 0.35f;
			slot.Vy = static_cast<float>(vy_q8) / static_cast<float>(InfantryPhysics::Q8) * 0.35f;
			slot.Vz = 0.0f;
			slot.Angle = 0.0f;
			slot.SpinRate = 0.0f;
			slot.Grounded = true;
			slot.BledOnLand = true;
			slot.Z = static_cast<float>(Corpse_Ground_Z(slot.X, slot.Y, slot.IsOnBridge));
		} else {
			slot.Vx = static_cast<float>(vx_q8) / static_cast<float>(InfantryPhysics::Q8);
			slot.Vy = static_cast<float>(vy_q8) / static_cast<float>(InfantryPhysics::Q8);
			slot.Vz = std::max(4.0f, static_cast<float>(vz_q8) / static_cast<float>(InfantryPhysics::Q8));
			slot.Angle = static_cast<float>(slot.SpinDir) * 0.25f;
			slot.SpinRate = static_cast<float>(slot.SpinDir) * (0.20f + static_cast<float>(snap.OwnerID & 3) * 0.04f);
		}
	}

	bool Has_Active_Corpse_For(int object_id)
	{
		if (object_id < 0) {
			return(false);
		}
		for (CorpseSlot const & slot : _Slots) {
			if (slot.Active && slot.OwnerID == object_id) {
				return(true);
			}
		}
		return(false);
	}

	void Draw(void)
	{
		if (!GpuSprite_Skip_Cpu || !Options.InfantryRagdolls || TacticalMap == nullptr || LogicalSurface == nullptr) {
			return;
		}
		int const cur_frame = static_cast<int>(Frame);
		int const dt = (_LastFrame >= 0 && cur_frame >= _LastFrame) ? std::min(cur_frame - _LastFrame, 4) : 1;
		_LastFrame = cur_frame;

		for (CorpseSlot & slot : _Slots) {
			if (!slot.Active) {
				continue;
			}
			for (int step = 0; step < dt; step++) {
				slot.Age++;
				if (slot.Age >= slot.MaxAge) {
					slot.Active = false;
					break;
				}
				Coord const cpos(static_cast<int>(slot.X), static_cast<int>(slot.Y), static_cast<int>(slot.Z));
				Cell const c = cpos.As_Cell();
				if (!Map.In_Radar(c)) {
					slot.Active = false;
					break;
				}
				CellClass const & cell = Map[c];
				if (slot.IsOnBridge && !cell.IsUnderBridge) {
					slot.IsOnBridge = false;
				}
				if (!slot.IsOnBridge && cell.Land_Type() == LAND_WATER) {
					slot.Active = false;
					break;
				}
				if (slot.Age > 4) {
					if (BuildingClass const * bldg = cell.Cell_Building()) {
						if (!bldg->Class->IsInvisibleInGame) {
							slot.Active = false;
							break;
						}
					}
				}

				int const gz_i = Corpse_Ground_Z(slot.X, slot.Y, slot.IsOnBridge);
				float const gz = static_cast<float>(gz_i);
				if (!slot.UnderHull) {
					if (slot.Z > gz || slot.Vz > 0.0f) {
						slot.Vz -= GRAVITY_PX_Z;
						slot.Vx *= 0.985f;
						slot.Vy *= 0.985f;
						slot.X += slot.Vx;
						slot.Y += slot.Vy;
						slot.Z += slot.Vz;
						slot.Angle += slot.SpinRate;
						if (slot.Z <= gz) {
							slot.Z = gz;
							if (!slot.BledOnLand && !slot.IsCyborg) {
								slot.BledOnLand = true;
								DamageFX::Corpse_Landed(Coord(static_cast<int>(slot.X), static_cast<int>(slot.Y), gz_i),
									static_cast<unsigned>(std::max(0, slot.OwnerID)), slot.Vx, slot.Vy);
							}
							if (!slot.Bounced && std::fabs(slot.Vz) > 6.0f) {
								slot.Bounced = true;
								slot.Vz = -slot.Vz * 0.30f;
								slot.Vx *= 0.65f;
								slot.Vy *= 0.65f;
								slot.SpinRate *= 0.5f;
							} else {
								slot.Vz = 0.0f;
								slot.SpinRate = 0.0f;
								slot.Angle = static_cast<float>(slot.SpinDir) * 1.48f;
							}
						}
					} else {
						if (!slot.BledOnLand && !slot.IsCyborg) {
							slot.BledOnLand = true;
							DamageFX::Corpse_Landed(Coord(static_cast<int>(slot.X), static_cast<int>(slot.Y), gz_i),
								static_cast<unsigned>(std::max(0, slot.OwnerID)), slot.Vx, slot.Vy);
						}
						bool const is_ice = (!slot.IsOnBridge && cell.Land_Type() == LAND_ICE);
						int const wet = slot.IsOnBridge ? 0 : std::max(IonStormClass::Sim_Wetness(), IonStormClass::Sim_Snow_Cover());
						float const decel = is_ice ? 0.40f : (wet > 256 ? 0.85f : 1.35f);
						float const spd = std::sqrt(slot.Vx * slot.Vx + slot.Vy * slot.Vy);
						if (spd <= decel) {
							slot.Vx = 0.0f;
							slot.Vy = 0.0f;
							slot.Grounded = true;
							slot.Angle = 0.0f;
						} else {
							float const keep = (spd - decel) / spd;
							slot.Vx *= keep;
							slot.Vy *= keep;
							slot.X += slot.Vx;
							slot.Y += slot.Vy;
						}
						slot.Z = gz;
					}
				} else {
					slot.Z = gz;
				}
			}

			if (!slot.Active || slot.Shape == nullptr || slot.Converter == nullptr) {
				continue;
			}
			int const draw_shape = slot.Grounded ? slot.RestShapeNum : slot.ShapeNum;
			Rect const image = slot.Shape->Get_Rect(draw_shape);
			if (image.Width <= 0 || image.Height <= 0) {
				continue;
			}

			Coord const draw_coord(static_cast<int>(slot.X), static_cast<int>(slot.Y), static_cast<int>(slot.Z));
			Point2D pt;
			if (!TacticalMap->Coord_To_Pixel(draw_coord, pt)) {
				continue;
			}
			int const gz_i = Corpse_Ground_Z(slot.X, slot.Y, slot.IsOnBridge);
			int const fade_window = (slot.MaxAge >= REST_CORPSE_LIFE_FRAMES) ? 45 : 14;
			int const fade_start = slot.MaxAge - fade_window;
			ShapeFlags_Type fade_flag = SHAPE_NORMAL;
			if (slot.Age > fade_start) {
				int const rem = slot.MaxAge - slot.Age;
				if (rem <= fade_window / 3) {
					fade_flag = SHAPE_TRANSLUCENT75;
				} else if (rem <= (fade_window * 2) / 3) {
					fade_flag = SHAPE_TRANSLUCENT50;
				} else {
					fade_flag = SHAPE_TRANSLUCENT25;
				}
			}

			// Draw shadow at ground plane underneath the tumbling/resting corpse.
			Point2D spt;
			if (TacticalMap->Coord_To_Pixel(Coord(static_cast<int>(slot.X), static_cast<int>(slot.Y), gz_i), spt)) {
				int const sh_frame = (slot.ShadowOffset > 0 && draw_shape + slot.ShadowOffset < slot.Shape->Get_Count())
					? (draw_shape + slot.ShadowOffset)
					: draw_shape;
				ShapeFlags_Type const sflags = ShapeFlags_Type(SHAPE_DARKEN | SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ZGRAD);
				Draw_Shape(*LogicalSurface, *NormalDrawer, slot.Shape, sh_frame, spt, TacticalRect, sflags, nullptr, -4);
			}

			float const w = static_cast<float>(image.Width);
			float const h = static_cast<float>(image.Height);
			float const sx = slot.Grounded ? (slot.UnderHull ? 1.08f : 1.0f) : 1.0f;
			float const sy = slot.Grounded ? (slot.UnderHull ? 0.86f : 1.0f) : 0.90f;
			float screen[8];
			float local[8];
			Build_Transform_Quad(w, h, w * 0.5f, h * 0.5f, slot.Grounded ? 0.0f : slot.Angle, sx, sy, screen, local);

			GpuSprite_Set_Warp(screen, local);
			ShapeFlags_Type const bflags = ShapeFlags_Type(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA | SHAPE_ZGRAD | fade_flag);
			Draw_Shape(*LogicalSurface, *slot.Converter, slot.Shape, draw_shape, pt, TacticalRect, bflags, nullptr, -10, ZGRAD_90DEG, slot.Brightness);
			GpuSprite_Clear_Warp();
		}
	}

	void Clear(void)
	{
		for (CorpseSlot & slot : _Slots) {
			slot = CorpseSlot{};
		}
		_NextSlot = 0;
		_LastFrame = -1;
	}
}
