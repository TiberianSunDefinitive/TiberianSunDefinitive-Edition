/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "gpufps.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "aircraft.h"
#include "anim.h"
#include "animtype.h"
#include "bridge3d.h"
#include "building.h"
#include "building3d.h"
#include "bullet.h"
#include "cell.h"
#include "coord.h"
#include "display.h"
#include "ebolt.h"
#include "fpsview.h"
#include "globals.h"
#include "goptions.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "house.h"
#include "infantry.h"
#include "inline.h"
#include "ion.h"
#include "laser.h"
#include "lowbridge3d.h"
#include "map.h"
#include "narrowbridge3d.h"
#include "object.h"
#include "particle.h"
#include "ptype.h"
#include "renderinterp.h"
#include "scenario.h"
#include "session.h"
#include "suspension3d.h"
#include "tactical.h"
#include "techno.h"
#include "terrain.h"
#include "theatertraits.h"
#include "tibmodels.h"
#include "treelift.h"
#include "tunnel3d.h"
#include "unit.h"
#include "vein.h"
#include "vehicle3d.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace
{
struct FpsGatherScope
{
	FpsGatherScope(void)
	{
		Tactical_Set_Fps_Gather(true);
		GpuMesh_Set_Fps_Mode(true);
	}
	~FpsGatherScope(void)
	{
		GpuMesh_Set_Fps_Mode(false);
		Tactical_Set_Fps_Gather(false);
		RenderInterp::DrawOffset = Point2D(0, 0);
		RenderInterp::DrawZAdjust = 0;
		RenderInterp::Set_Draw_Rest(nullptr);
	}
};

struct GatherCandidate
{
	ObjectClass * Obj = nullptr;
	float Dist2 = 0.0f;
	float WorldPos[3] = {};
};


bool Is_Object_Hidden(ObjectClass const * obj)
{
	if (obj == nullptr || !MainWindow || Debug_Map || Session.ObiWan) {
		return false;
	}
	if (obj->Is_Techno()) {
		TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
		if (tech->Visual_Character() == VISUAL_HIDDEN) {
			return true;
		}
		Coord const c = obj->Center_Coord();
		Cell const cell = c.As_Cell();
		if (Map.Is_Valid(cell)) {
			CellClass const & cc = Map[cell];
			bool const allied = tech->IsOwnedByPlayer || tech->House == PlayerPtr
				|| (PlayerPtr != nullptr && tech->House != nullptr && PlayerPtr->Is_Ally(tech->House));
			if (!allied && !cc.IsMapped) {
				return true;
			}
			if (Scen != nullptr && Scen->Special.IsFogOfWar && !allied && cc.IsFogged && obj->RTTI != RTTI_BUILDING) {
				return true;
			}
		}
		return false;
	}
	Coord const c = obj->Center_Coord();
	Cell const cell = c.As_Cell();
	if (Map.Is_Valid(cell)) {
		CellClass const & cc = Map[cell];
		if (!cc.IsMapped) {
			return true;
		}
		if (Scen != nullptr && Scen->Special.IsFogOfWar && cc.IsFogged && obj->RTTI == RTTI_TERRAIN) {
			return true;
		}
	}
	return false;
}


void House_Color_Rgb(TechnoClass const * tech, float * rgb)
{
	if (tech != nullptr && tech->House != nullptr) {
		RGBClass const & c = tech->House->RemapColorRGB;
		rgb[0] = std::clamp(float(c.Get_Red()) / 255.0f, 0.15f, 1.0f);
		rgb[1] = std::clamp(float(c.Get_Green()) / 255.0f, 0.15f, 1.0f);
		rgb[2] = std::clamp(float(c.Get_Blue()) / 255.0f, 0.15f, 1.0f);
	} else {
		rgb[0] = 0.65f;
		rgb[1] = 0.68f;
		rgb[2] = 0.72f;
	}
}


void Emit_Fallback_Card(ObjectClass const * obj, float const world_pos[3], float radius)
{
	GpuFpsBillboard bb;
	bb.Pos[0] = world_pos[0];
	bb.Pos[1] = world_pos[1];
	bb.Pos[2] = world_pos[2] + radius * 0.85f;
	bb.Radius = radius;
	if (obj->Is_Techno()) {
		House_Color_Rgb(static_cast<TechnoClass const *>(obj), bb.Color);
	} else {
		bb.Color[0] = 0.42f;
		bb.Color[1] = 0.50f;
		bb.Color[2] = 0.36f;
	}
	bb.Color[3] = 0.85f;
	bb.Kind = 4;
	bb.Seed = float(obj->ID & 255) * 0.01f;
	bb.Additive = false;
	GpuFps_Add_Billboard(bb);
}


void Emit_Anim_Billboard(AnimClass const * anim, float const world_pos[3])
{
	if (anim == nullptr || anim->Class == nullptr || anim->Is_Invisible() || anim->Is_Disabled()) {
		return;
	}
	if (anim->IsBuildingAnim) {
		return;
	}
	char const * const name = anim->Class->Name();
	bool const is_smoke = name != nullptr && (std::strstr(name, "SMK") != nullptr || std::strstr(name, "SMOKE") != nullptr
		|| std::strstr(name, "DUST") != nullptr || std::strstr(name, "PUFF") != nullptr || std::strstr(name, "VAPOR") != nullptr);
	bool const is_muzzle = anim->Is_Gpu_Muzzle() || (name != nullptr && (std::strstr(name, "GUN") != nullptr
		|| std::strstr(name, "MGUN") != nullptr || std::strstr(name, "MUZZ") != nullptr || std::strstr(name, "SPARK") != nullptr));

	int const stages = std::max(anim->Class->Stages, 1);
	float const age = std::clamp(float(anim->Fetch_Stage()) / float(stages), 0.0f, 1.0f);
	float const fade = std::clamp(1.0f - age * 0.85f, 0.12f, 1.0f);

	GpuFpsBillboard bb;
	bb.Pos[0] = world_pos[0];
	bb.Pos[1] = world_pos[1];
	bb.Pos[2] = world_pos[2] + (is_smoke ? (8.0f + age * 14.0f) : 5.0f);
	bb.Seed = float((anim->ID * 37) & 255) * 0.01f;

	if (is_smoke) {
		bb.Radius = 10.0f + age * 14.0f;
		bb.Color[0] = 0.42f;
		bb.Color[1] = 0.42f;
		bb.Color[2] = 0.44f;
		bb.Color[3] = 0.62f * fade;
		bb.Kind = 2;
		bb.Additive = false;
	} else if (is_muzzle) {
		bb.Radius = 8.0f + (1.0f - age) * 4.0f;
		bb.Color[0] = 1.0f;
		bb.Color[1] = 0.84f;
		bb.Color[2] = 0.42f;
		bb.Color[3] = 0.92f * fade;
		bb.Kind = 0;
		bb.Additive = true;
	} else {
		float const blast_scale = (anim->Class->Damage > 0.5) ? 22.0f : 14.0f;
		bb.Radius = blast_scale * (0.55f + 0.65f * std::sin(age * FpsCoord::PI_F));
		bb.Color[0] = 1.0f;
		bb.Color[1] = 0.56f;
		bb.Color[2] = 0.16f;
		bb.Color[3] = 0.95f * fade;
		bb.Kind = 1;
		bb.Additive = true;
	}
	GpuFps_Add_Billboard(bb);
}


void Emit_Bullet_Billboard(BulletClass const * bullet, float const world_pos[3])
{
	if (bullet == nullptr) {
		return;
	}
	GpuFpsBillboard bb;
	bb.Pos[0] = world_pos[0];
	bb.Pos[1] = world_pos[1];
	bb.Pos[2] = world_pos[2] + 2.0f;
	bb.Radius = bullet->Is_Homing() ? 6.5f : 4.5f;
	bb.Color[0] = 1.0f;
	bb.Color[1] = bullet->Is_Homing() ? 0.65f : 0.88f;
	bb.Color[2] = bullet->Is_Homing() ? 0.22f : 0.45f;
	bb.Color[3] = 0.95f;
	bb.Kind = 0;
	bb.Seed = float(bullet->ID & 255) * 0.01f;
	bb.Additive = true;
	GpuFps_Add_Billboard(bb);
}


void Emit_Particle_Billboard(ParticleClass const * part, float const world_pos[3])
{
	if (part == nullptr || part->Class == nullptr) {
		return;
	}
	GpuFpsBillboard bb;
	bb.Pos[0] = world_pos[0];
	bb.Pos[1] = world_pos[1];
	bb.Pos[2] = world_pos[2] + 3.0f;
	bb.Seed = float((part->ID * 19) & 255) * 0.01f;

	switch (part->Class->BehavesLike) {
		case BEHAVIOR_SMOKE:
			bb.Radius = 9.0f;
			bb.Color[0] = 0.45f; bb.Color[1] = 0.45f; bb.Color[2] = 0.47f; bb.Color[3] = 0.55f;
			bb.Kind = 2;
			bb.Additive = false;
			break;
		case BEHAVIOR_GAS:
		case BEHAVIOR_WEAKGAS:
			bb.Radius = 11.0f;
			bb.Color[0] = 0.34f; bb.Color[1] = 0.72f; bb.Color[2] = 0.28f; bb.Color[3] = 0.48f;
			bb.Kind = 2;
			bb.Additive = false;
			break;
		case BEHAVIOR_FIRE:
			bb.Radius = 8.5f;
			bb.Color[0] = 1.0f; bb.Color[1] = 0.52f; bb.Color[2] = 0.14f; bb.Color[3] = 0.88f;
			bb.Kind = 1;
			bb.Additive = true;
			break;
		case BEHAVIOR_RAILGUN:
		case BEHAVIOR_SPARK:
			bb.Radius = 5.0f;
			bb.Color[0] = std::clamp(float(part->Color.Get_Red()) / 255.0f, 0.2f, 1.0f);
			bb.Color[1] = std::clamp(float(part->Color.Get_Green()) / 255.0f, 0.2f, 1.0f);
			bb.Color[2] = std::clamp(float(part->Color.Get_Blue()) / 255.0f, 0.2f, 1.0f);
			bb.Color[3] = 0.90f;
			bb.Kind = 0;
			bb.Additive = true;
			break;
		default:
			bb.Radius = 7.0f;
			bb.Color[0] = 0.72f; bb.Color[1] = 0.78f; bb.Color[2] = 0.82f; bb.Color[3] = 0.60f;
			bb.Kind = 2;
			bb.Additive = false;
			break;
	}
	GpuFps_Add_Billboard(bb);
}


void Gather_Beams(FpsFrustum const & frustum)
{
	for (int i = 0; i < LaserDrawClass::LaserDraws.Count(); ++i) {
		LaserDrawClass const * laser = LaserDrawClass::LaserDraws[i];
		if (laser == nullptr || (laser->Blinks && laser->BlinkState)) {
			continue;
		}
		GpuFpsBeam bm;
		FpsCoord::Lepton_To_World(laser->Start.X, laser->Start.Y, laser->Start.Z, bm.Start);
		FpsCoord::Lepton_To_World(laser->End.X, laser->End.Y, laser->End.Z, bm.End);
		float const mid_x = 0.5f * (bm.Start[0] + bm.End[0]);
		float const mid_y = 0.5f * (bm.Start[1] + bm.End[1]);
		float const mid_z = 0.5f * (bm.Start[2] + bm.End[2]);
		float const dx = bm.End[0] - bm.Start[0];
		float const dy = bm.End[1] - bm.Start[1];
		float const dz = bm.End[2] - bm.Start[2];
		float const half_len = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
		if (!frustum.Sphere_Visible(mid_x, mid_y, mid_z, half_len + 16.0f)) {
			continue;
		}
		float intensity = 1.0f;
		if (laser->Fades && laser->Duration > 0) {
			float const t = std::clamp(float(laser->Fetch_Stage()) / float(laser->Duration), 0.0f, 1.0f);
			intensity = laser->StartIntensity + (laser->EndIntensity - laser->StartIntensity) * t;
		}
		RGBClass const & col = (laser->OuterColor.Get_Red() + laser->OuterColor.Get_Green() + laser->OuterColor.Get_Blue() > 0)
			? laser->OuterColor : laser->InnerColor;
		bm.Color[0] = std::clamp(float(col.Get_Red()) / 255.0f, 0.1f, 1.0f);
		bm.Color[1] = std::clamp(float(col.Get_Green()) / 255.0f, 0.1f, 1.0f);
		bm.Color[2] = std::clamp(float(col.Get_Blue()) / 255.0f, 0.1f, 1.0f);
		bm.Color[3] = std::clamp(intensity, 0.15f, 1.0f);
		bm.HalfWidth = (laser->FxStyle == LaserDrawClass::FX_BIG_LASER || laser->FxStyle == LaserDrawClass::FX_ION_LIGHTNING) ? 4.2f
			: ((laser->FxStyle == LaserDrawClass::FX_RAIL) ? 3.0f : 2.2f);
		GpuFps_Add_Beam(bm);
	}

	for (int i = 0; i < EBoltDrawClass::ActiveBolts.Count(); ++i) {
		EBoltDrawClass const * bolt = EBoltDrawClass::ActiveBolts[i];
		if (bolt == nullptr) {
			continue;
		}
		float p0[3], p1[3];
		FpsCoord::Lepton_To_World(bolt->Start.X, bolt->Start.Y, bolt->Start.Z, p0);
		FpsCoord::Lepton_To_World(bolt->End.X, bolt->End.Y, bolt->End.Z, p1);
		float const mid_x = 0.5f * (p0[0] + p1[0]);
		float const mid_y = 0.5f * (p0[1] + p1[1]);
		float const mid_z = 0.5f * (p0[2] + p1[2]);
		float const half_len = 0.5f * std::sqrt(
			(p1[0] - p0[0]) * (p1[0] - p0[0]) + (p1[1] - p0[1]) * (p1[1] - p0[1]) + (p1[2] - p0[2]) * (p1[2] - p0[2]));
		if (!frustum.Sphere_Visible(mid_x, mid_y, mid_z, half_len + 20.0f)) {
			continue;
		}
		float const life_t = (bolt->Lifetime > 0) ? std::clamp(1.0f - float(bolt->Age) / float(bolt->Lifetime), 0.15f, 1.0f) : 1.0f;
		// Emit a 3-segment jagged electric arc between Start and End.
		float pts[4][3];
		for (int c = 0; c < 3; ++c) {
			pts[0][c] = p0[c];
			pts[3][c] = p1[c];
		}
		for (int seg = 1; seg <= 2; ++seg) {
			float const f = float(seg) / 3.0f;
			uint32_t const h = (bolt->Seed * 2654435761u) ^ uint32_t(seg * 97 + bolt->Age * 131);
			float const jx = (float(int(h & 255u) - 128) / 128.0f) * 8.0f;
			float const jy = (float(int((h >> 8) & 255u) - 128) / 128.0f) * 8.0f;
			float const jz = (float(int((h >> 16) & 255u) - 128) / 128.0f) * 6.0f;
			pts[seg][0] = p0[0] + (p1[0] - p0[0]) * f + jx;
			pts[seg][1] = p0[1] + (p1[1] - p0[1]) * f + jy;
			pts[seg][2] = p0[2] + (p1[2] - p0[2]) * f + jz;
		}
		for (int seg = 0; seg < 3; ++seg) {
			GpuFpsBeam bm;
			std::copy(pts[seg], pts[seg] + 3, bm.Start);
			std::copy(pts[seg + 1], pts[seg + 1] + 3, bm.End);
			bm.HalfWidth = 2.6f;
			bm.Color[0] = 0.45f;
			bm.Color[1] = 0.82f;
			bm.Color[2] = 1.0f;
			bm.Color[3] = life_t;
			GpuFps_Add_Beam(bm);
		}
	}
}
}	// namespace


void GpuFps_Gather_Scene(Tactical & tactical, FpsViewState const & state, int frame_w, int frame_h)
{
	FpsGatherScope gather_scope;
	GpuFps_Begin_Frame();

	float const aspect = float(std::max(frame_w, 1)) / float(std::max(frame_h, 1));
	FpsFrustum const frustum = FpsFrustum::Build(state, aspect);

	// 1. Build terrain mesh, cliff skirts, and water surface first so GpuTerrain_True_Colour_Frame() is active.
	GpuTerrainView view;
	view.TactX = TacticalRect.X;
	view.TactY = TacticalRect.Y;
	view.TactW = std::max(TacticalRect.Width, 1);
	view.TactH = std::max(TacticalRect.Height, 1);
	view.TacPixelX = tactical.TacPixelX;
	view.TacPixelY = tactical.TacPixelY;
	view.FrameW = std::max(frame_w, 1);
	view.FrameH = std::max(frame_h, 1);
	view.FrameNumber = Frame;
	view.ReplaceEdges = false;
	view.FogOfWar = (Scen != nullptr && Scen->Special.IsFogOfWar);
	view.ObiWan = (Session.ObiWan != 0);
	view.Water = GpuSprite_Skip_Cpu;
	view.WaterClock = float(RenderInterp::Game_Seconds() * 15.0);
	view.SnowTheatre = (Scen != nullptr && Scen->Theater == THEATER_SNOW);
	view.ClearGrass = (Scen != nullptr && Theater_Traits(Scen->Theater).IsClearGrass);
	view.Night = std::clamp(float(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float base_east = 1.0f;
	float base_north = 0.0f;
	IonStormClass::Render_Base_Wind(base_east, base_north);
	float const bx = base_east + base_north;
	float const by = base_east - base_north;
	float const bl = std::sqrt(bx * bx + by * by);
	view.WindX = (bl > 0.001f) ? (bx / bl) : 0.70710678f;
	view.WindY = (bl > 0.001f) ? (by / bl) : 0.70710678f;
	view.Storm = IonStormClass::Is_Ion_Storm_Active() || IonStormClass::Render_Blizzard_Level() > 0.25f;
	view.Ion = std::clamp(IonStormClass::Render_Ion_Storm(), 0.0f, 1.0f);
	view.GpuLights = false;

	GpuTerrain_Prepare_Fps(state, frustum, view);
	GpuMesh_Set_Map_Corner(tactical.TacPixelX, tactical.TacPixelY);

	// 2. Update 3D bridge and tunnel systems, then gather frustum-visible supports, tunnels, overlays, Tiberium, and veins.
	Bridge3D::Update();
	LowBridge3D::Update();
	NarrowBridge3D::Update();
	Suspension3D::Update();
	Tunnel3D::Update();

	auto cell_in_frustum = [&](Cell const & c) -> bool {
		if (!Map.In_Radar(c)) {
			return false;
		}
		CellClass const & cc = Map[c];
		if (!Session.ObiWan && !Debug_Map && !cc.IsMapped) {
			return false;
		}
		float const z = float(cc.Height) * float(FpsCoord::LEVEL_LEPTONS * FpsCoord::LEPTON_TO_MESH);
		return frustum.Cell_Visible(c.X, c.Y, z - 24.0f, z + 110.0f);
	};

	Bridge3D::Draw_Supports(TacticalRect, cell_in_frustum);
	NarrowBridge3D::Draw_Supports(TacticalRect, cell_in_frustum);
	Tunnel3D::Draw(TacticalRect, cell_in_frustum);

	int const map_min_x = std::max(0, Map.MapRect.X);
	int const map_min_y = std::max(0, Map.MapRect.Y);
	int const map_max_x = std::max(map_min_x, Map.MapRect.X + Map.MapRect.Width - 1);
	int const map_max_y = std::max(map_min_y, Map.MapRect.Y + Map.MapRect.Height - 1);
	int min_cx = map_min_x, min_cy = map_min_y, max_cx = map_max_x, max_cy = map_max_y;
	frustum.Horizontal_Cell_Bounds(state.FarZ, map_min_x, map_min_y, map_max_x, map_max_y, min_cx, min_cy, max_cx, max_cy);

	for (int cy = min_cy; cy <= max_cy; ++cy) {
		for (int cx = min_cx; cx <= max_cx; ++cx) {
			Cell const cell_id(cx, cy);
			if (!Map.In_Radar(cell_id)) {
				continue;
			}
			CellClass & cc = Map[cell_id];
			if (cc.Overlay == OVERLAY_NONE && !cc.Has_Span_Wreck()) {
				continue;
			}
			if (!cell_in_frustum(cell_id)) {
				continue;
			}
			Point2D pixel;
			tactical.Coord_To_Pixel(Coord_Whole(cell_id), pixel);
			pixel.X += ISO_TILE_PIXEL_W / -2;
			if (cc.Overlay != OVERLAY_NONE) {
				cc.Draw_Overlay(pixel, TacticalRect);
			} else {
				cc.Draw_Span_Wreck(pixel, TacticalRect);
			}
		}
	}
	VeinholeMonsterClass::Draw_All();

	// 3. Gather all frustum-visible objects across ground/air/top layers and sort nearest-first.
	static std::vector<GatherCandidate> candidates;
	candidates.clear();
	static LayerType const layers[3] = { LAYER_GROUND, LAYER_AIR, LAYER_TOP };
	for (LayerType layer : layers) {
		int const count = DisplayClass::Layer[layer].Count();
		for (int i = 0; i < count; ++i) {
			ObjectClass * obj = DisplayClass::Layer[layer][i];
			if (obj == nullptr || obj->IsInLimbo || !obj->IsDown) {
				continue;
			}
			if (obj == state.HideObject || (state.AttachedObjectId >= 0 && obj->ID == state.AttachedObjectId)) {
				continue;
			}
			if (Is_Object_Hidden(obj)) {
				continue;
			}
			Coord draw_coord = obj->Center_Coord();
			RTTIType const rtti = obj->RTTI;
			if (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY || rtti == RTTI_AIRCRAFT) {
				Coord lerped;
				if (RenderInterp::Lerp(obj, lerped)) {
					draw_coord = lerped;
				}
			}
			float wp[3];
			FpsCoord::Lepton_To_World(draw_coord.X, draw_coord.Y, draw_coord.Z, wp);
			float const radius = (rtti == RTTI_BUILDING) ? 130.0f
				: ((rtti == RTTI_TERRAIN || rtti == RTTI_AIRCRAFT) ? 75.0f
				: ((rtti == RTTI_UNIT) ? 55.0f : 32.0f));
			if (!frustum.Sphere_Visible(wp[0], wp[1], wp[2] + radius * 0.35f, radius)) {
				continue;
			}
			float const dx = wp[0] - state.EyeWorld[0];
			float const dy = wp[1] - state.EyeWorld[1];
			float const dz = wp[2] - state.EyeWorld[2];
			candidates.push_back(GatherCandidate{ obj, dx * dx + dy * dy + dz * dz, { wp[0], wp[1], wp[2] } });
		}
	}

	std::sort(candidates.begin(), candidates.end(), [](GatherCandidate const & a, GatherCandidate const & b) {
		return a.Dist2 < b.Dist2;
	});

	// 4. Submit 3D meshes and world-space FX billboards in nearest-first order.
	for (GatherCandidate const & cand : candidates) {
		ObjectClass * obj = cand.Obj;
		RTTIType const rtti = obj->RTTI;

		if (rtti == RTTI_BUILDING) {
			BuildingClass * b = static_cast<BuildingClass *>(obj);
			if (b->Class == nullptr || b->Class->IsInvisibleInGame) {
				continue;
			}
			Point2D point;
			tactical.Coord_To_Pixel(b->Render_Coord(), point);
			int const before = GpuMesh_Draw_Count();
			bool drew = false;
			if (Vehicle3D::Takes_Over(*b)) {
				drew = Vehicle3D::Draw(*b, point, TacticalRect);
			} else {
				drew = Building3D::Draw(*b, point, TacticalRect);
			}
			int const flag_scheme = Tech_Flag_Scheme(*b);
			if (flag_scheme >= 0) {
				Building3D::Draw_Tech_Flag(*b, point, TacticalRect, flag_scheme, true);
			}
			if (!drew && GpuMesh_Draw_Count() == before && b->Get_Image_Data() != nullptr) {
				Emit_Fallback_Card(obj, cand.WorldPos, 24.0f);
			}
		} else if (rtti == RTTI_TERRAIN) {
			TerrainClass * t = static_cast<TerrainClass *>(obj);
			Cell const tc = t->PositionCoord.As_Cell();
			int const tree_lift = Map.Is_Valid(tc) ? TreeLift_Pixels(Map[tc]) : 0;
			Point2D point = tactical.Coord_To_Pixel_Absolute(t->PositionCoord)
				- Point2D(tactical.TacPixelX, tactical.TacPixelY)
				- Point2D(0, tree_lift);
			if (GpuTerrain_Soft_Mesh_Active()) {
				if (Map.In_Radar(tc) && !Map[tc].IsBridgeDeck && !Map[tc].IsUnderBridge) {
					float const dh = GpuTerrain_Soft_Delta_Levels(t->PositionCoord.X, t->PositionCoord.Y);
					point.Y -= int(std::lround(dh * float(LEVEL_PIXEL_H_1)));
				}
			}
			t->Draw_It(point, TacticalRect);
		} else if (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY || rtti == RTTI_AIRCRAFT) {
			Coord const sim_coord = obj->Center_Coord();
			Coord draw_coord;
			bool const smoothed = RenderInterp::Lerp(obj, draw_coord);
			RenderInterp::DrawOffset = Point2D(0, 0);
			RenderInterp::DrawZAdjust = 0;
			if (smoothed) {
				RenderInterp::DrawOffset = tactical.Coord_To_Pixel_Absolute(draw_coord) - tactical.Coord_To_Pixel_Absolute(sim_coord);
				RenderInterp::DrawZAdjust = -(Tactical::Z_Lepton_To_Pixel(draw_coord.Z) - Tactical::Z_Lepton_To_Pixel(sim_coord.Z));
			}
			float rest_lift = 0.0f;
			TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
			if ((rtti == RTTI_UNIT || rtti == RTTI_INFANTRY) && !tech->IsOnBridge && obj->Get_Height_AGL() == 0) {
				Coord const at = smoothed ? draw_coord : sim_coord;
				Cell const ac = at.As_Cell();
				if (Map.In_Radar(ac)) {
					int const lift = LowBridge3D::Lift_Leptons(Map[ac], at.X & 0xFF, at.Y & 0xFF);
					if (lift > 0) {
						RenderInterp::DrawOffset.Y -= Tactical::Z_Lepton_To_Pixel(lift);
					}
				}
				if (GpuTerrain_Soft_Mesh_Active()) {
					float const dh = GpuTerrain_Soft_Delta_Levels(at.X, at.Y);
					if (std::fabs(dh) > 0.002f) {
						float const lift = dh * float(LEVEL_PIXEL_H_1);
						int const whole = int(std::lround(lift));
						RenderInterp::DrawOffset.Y -= whole;
						RenderInterp::DrawZAdjust -= whole;
						rest_lift = lift - float(whole);
					}
				}
			}
			RenderInterp::Set_Draw_Rest(smoothed ? &draw_coord : &sim_coord, rest_lift);

			int const before = GpuMesh_Draw_Count();
			Rect clip = TacticalRect;
			obj->Render(clip, true, false);

			RenderInterp::DrawOffset = Point2D(0, 0);
			RenderInterp::DrawZAdjust = 0;
			RenderInterp::Set_Draw_Rest(nullptr);

			if (GpuMesh_Draw_Count() == before && tech->Visual_Character() != VISUAL_HIDDEN) {
				Emit_Fallback_Card(obj, cand.WorldPos, (rtti == RTTI_INFANTRY) ? 7.0f : 14.0f);
			}
		} else if (rtti == RTTI_ANIM) {
			Emit_Anim_Billboard(static_cast<AnimClass const *>(obj), cand.WorldPos);
		} else if (rtti == RTTI_BULLET) {
			Emit_Bullet_Billboard(static_cast<BulletClass const *>(obj), cand.WorldPos);
		} else if (rtti == RTTI_PARTICLE) {
			Emit_Particle_Billboard(static_cast<ParticleClass const *>(obj), cand.WorldPos);
		}
	}

	// 5. Gather active 3D laser beams and electric bolts.
	Gather_Beams(frustum);

	// 6. Finalize instanced Tiberium crystal & 3D vein batches before bgfx submission.
	TibModels::Finish();
}
