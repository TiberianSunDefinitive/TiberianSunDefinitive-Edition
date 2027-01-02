/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "amphibfx.h"

#include "_map.h"
#include "_tactica.h"
#include "amphibfxmath.h"
#include "bgfxbackend.h"
#include "cell.h"
#include "devoptions.h"
#include "globals.h"
#include "gpucfx.h"
#include "gpumesh.h"
#include "gputerrain.h"
#include "idleanim.h"
#include "ion.h"
#include "mechprint.h"
#include "motlib.h"
#include "options.h"
#include "renderinterp.h"
#include "scenario.h"
#include "shaderfx.h"
#include "tactical.h"
#include "unit.h"
#include "unittype.h"
#include "vehicle3d.h"
#include "voxelalt.h"
#include "voxlib.h"
#include "waterline.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace {

	using namespace AmphibFXMath;

	struct UnitTrack
	{
		UnitClass const * Object = nullptr;		// Identity check only; never dereferenced when stale.
		TransitionState Trans;
		HullSamples LastSamples;
		HullAxes LastAxes;
		Coord LastCoord = COORD_NONE;
		float LastHeading = 0.0f;
		Vec2 VelWorld;
		float SpeedLpt = 0.0f;
		float TurnRate = 0.0f;
		double LastClock = -1.0;
		double LastEmitClock = -1.0;
		double LastFoamClock = -1.0;
		uint32_t EmitSeq = 0;
	};

	struct SplashPlume
	{
		bool Used = false;
		Coord Origin;
		Vec2 ThrowDir;
		float Birth = 0.0f;
		float Life = 0.45f;
		float Scale = 1.0f;
		float Upward = 1.0f;
		float Spread = 1.0f;
		float Alpha = 0.85f;
		float Seed = 0.0f;
		bool Cascade = false;
	};

	struct SplashDrop
	{
		bool Used = false;
		Coord Origin;
		float Vx = 0.0f;
		float Vy = 0.0f;
		float Vz = 0.0f;
		float Birth = 0.0f;
		float Life = 0.55f;
		float RadiusPx = 6.0f;
		float Alpha = 0.72f;
		float Seed = 0.0f;
		bool Mist = false;
	};

	struct SplashFoam
	{
		bool Used = false;
		Coord Origin;
		Vec2 Axis;
		float DriftLps = 0.0f;
		float Birth = 0.0f;
		float Life = 0.65f;
		float LenPx = 22.0f;
		float WidPx = 15.0f;
		float VCrest = 0.65f;
		float Alpha = 0.62f;
		float Seed = 0.0f;
	};

	constexpr int PLUME_POOL = 256;
	constexpr int DROP_POOL = 384;
	constexpr int FOAM_POOL = 160;
	constexpr double TRACK_STALE_S = 6.0;
	constexpr float GRAVITY_LPS2 = 620.0f;

	std::unordered_map<int, UnitTrack> _Tracks;
	std::unordered_map<int, float> _DraftCache;
	double _LastPruneClock = -1.0;

	SplashPlume _Plumes[PLUME_POOL];
	int _PlumeHead = 0;

	SplashDrop _Drops[DROP_POOL];
	int _DropHead = 0;

	SplashFoam _Foams[FOAM_POOL];
	int _FoamHead = 0;


	bool Has_Water_Hull(UnitClass const & unit)
	{
		if (unit.Class == nullptr || unit.Class->IsTurretEquipped) {
			return(false);
		}
		if (std::strcmp(unit.Class->IniName, "APC") != 0) {
			return(false);
		}
		if (unit.Class->AuxVoxel.VoxLib != nullptr && !unit.Class->AuxVoxel.VoxLib->Load_Failed()) {
			return(true);
		}
		if (unit.Class->IsWaterAlt && Vehicle3D::Has_Candidate(*unit.Class)) {
			char water_name[32];
			if (VoxelAlt::Format_Part_Name(unit.Class->Graphic_Name(), "W", water_name, sizeof(water_name))
				&& GpuMesh_Has_Model(water_name)) {
				return(true);
			}
		}
		return(false);
	}


	float Measure_Voxel_Top_Z(VoxelDataStruct const & vox)
	{
		if (vox.VoxLib == nullptr || vox.VoxLib->Load_Failed()) {
			return(-1.0e6f);
		}
		unsigned const layers = vox.VoxLib->Get_Layer_Count();
		if (layers == 0) {
			return(-1.0e6f);
		}
		bool const has_mot = vox.MotLib != nullptr && !vox.MotLib->Load_Failed() && vox.MotLib->Get_Frame_Count() > 0;
		float max_z = -1.0e6f;
		for (unsigned l = 0; l < layers; ++l) {
			VoxelLibrary::LayerInfoStruct const & info = vox.VoxLib->Get_Layer_Info(static_cast<int>(l), 0);
			Matrix3D mtx(true);
			if (has_mot && static_cast<int>(l) < vox.MotLib->Get_Layer_Count()) {
				mtx = vox.MotLib->Get_Layer_Matrix(static_cast<int>(l), 0);
			}
			for (int c = 0; c < VOXEL_BOUNDS_COUNT; ++c) {
				Vector3 const p = mtx * info.BoxCorner[c];
				if (p.Z > max_z) {
					max_z = p.Z;
				}
			}
		}
		return(max_z);
	}


	float Draft_Vox_For(UnitTypeClass const & cls)
	{
		int const type_id = cls.Fetch_Heap_ID();
		auto const it = _DraftCache.find(type_id);
		if (it != _DraftCache.end()) {
			return(it->second);
		}
		float draft = DEFAULT_DRAFT_VOX;
		if (!cls.IsTurretEquipped && cls.AuxVoxel.VoxLib != nullptr && !cls.AuxVoxel.VoxLib->Load_Failed()) {
			float const land_top = Measure_Voxel_Top_Z(cls.Voxel);
			float const water_top = Measure_Voxel_Top_Z(cls.AuxVoxel);
			if (land_top > -1.0e5f && water_top > -1.0e5f) {
				float const diff = land_top - water_top;
				if (diff >= 1.5f && diff <= 12.0f) {
					draft = diff;
				}
			}
		} else if (!cls.IsTurretEquipped && cls.IsWaterAlt && Vehicle3D::Has_Candidate(cls)) {
			char water_name[32];
			float land_lo[3] = {}, land_hi[3] = {};
			float water_lo[3] = {}, water_hi[3] = {};
			if (VoxelAlt::Format_Part_Name(cls.Graphic_Name(), "W", water_name, sizeof(water_name))
				&& GpuMesh_Bounds(cls.Graphic_Name(), land_lo, land_hi)
				&& GpuMesh_Bounds(water_name, water_lo, water_hi)) {
				float const diff = land_hi[2] - water_hi[2];
				if (diff >= 1.5f && diff <= 12.0f) {
					draft = diff;
				}
			}
		}
		_DraftCache.emplace(type_id, draft);
		return(draft);
	}


	bool Allowed_In_Water(UnitClass const & unit)
	{
		if (!unit.IsActive || unit.IsInLimbo || unit.IsSinking || unit.IsInTransport || unit.CurrentTube >= 0) {
			return(false);
		}
		if (unit.IsOnBridge || unit.HeightAGL >= LEVEL_LEPTON_H) {
			return(false);
		}
		Cell const cell = unit.Get_Cell();
		if (Map.Is_Valid(cell) && Map[cell].Is_Overlay_Low_Bridge()) {
			return(false);
		}
		return(true);
	}


	float Cell_Wetness_Fallback(Cell const & c)
	{
		if (!Map.Is_Valid(c)) {
			return(0.0f);
		}
		CellClass const & cc = Map[c];
		if (cc.Is_Overlay_Low_Bridge()) {
			return(0.0f);
		}
		if (cc.Land_Type() == LAND_WATER) {
			return(1.0f);
		}
		if (cc.Is_Tile_With_Water()) {
			return(0.42f);
		}
		return(0.0f);
	}


	float Sample_Point_Wetness(int lepton_x, int lepton_y)
	{
		Coord const pt(lepton_x, lepton_y, 0);
		Cell const cell = pt.As_Cell();
		if (!Map.In_Radar(cell)) {
			return(0.0f);
		}
		float const fine = GpuTerrain_Water_Depth_At(lepton_x, lepton_y);
		if (fine >= 0.0f) {
			if (fine > 0.0f) {
				return(Wetness_From_Depth(fine));
			}
			// Fine depth field reports 0 on dry bank texels; keep water if cell itself is open water.
			return(Map[cell].Land_Type() == LAND_WATER ? 1.0f : 0.0f);
		}

		// Without the depth the ground's own picture tells where the water begins. The green water of the Badlands is not told
		// from land by its colour, so there the kind of the cells has to do.
		float const shown = GpuTerrain_Water_Share_At(lepton_x, lepton_y);
		if (shown >= 0.0f && Scen != nullptr && Scen->Theater != THEATER_BADLANDS) {
			return(shown);
		}

		// Smooth bilinear fallback across the four nearest cell centers there and when CPU-rendered.
		float const fx = static_cast<float>(lepton_x) / static_cast<float>(CELL_LEPTON_W) - 0.5f;
		float const fy = static_cast<float>(lepton_y) / static_cast<float>(CELL_LEPTON_H) - 0.5f;
		int const x0 = static_cast<int>(std::floor(fx));
		int const y0 = static_cast<int>(std::floor(fy));
		float const ax = std::clamp(fx - static_cast<float>(x0), 0.0f, 1.0f);
		float const ay = std::clamp(fy - static_cast<float>(y0), 0.0f, 1.0f);
		float const w00 = Cell_Wetness_Fallback(Cell(x0, y0));
		float const w10 = Cell_Wetness_Fallback(Cell(x0 + 1, y0));
		float const w01 = Cell_Wetness_Fallback(Cell(x0, y0 + 1));
		float const w11 = Cell_Wetness_Fallback(Cell(x0 + 1, y0 + 1));
		float const top = w00 + (w10 - w00) * ax;
		float const bot = w01 + (w11 - w01) * ax;
		return(top + (bot - top) * ay);
	}


	void Draw_Coord_And_Heading(UnitClass const & unit, Coord & out_coord, float & out_heading)
	{
		out_coord = unit.PositionCoord;
		unsigned short body = static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int());
		RenderInterp::Lerp(&unit, out_coord, &body, nullptr);
		out_heading = static_cast<float>(DirType(body).As_Radian());
	}


	void Prune_Tracks(double now)
	{
		if (_LastPruneClock >= 0.0 && now >= _LastPruneClock && (now - _LastPruneClock) < 2.0) {
			return;
		}
		_LastPruneClock = now;
		for (auto it = _Tracks.begin(); it != _Tracks.end(); ) {
			if (now < it->second.LastClock || (now - it->second.LastClock) > TRACK_STALE_S) {
				it = _Tracks.erase(it);
			} else {
				++it;
			}
		}
	}


	UnitTrack & Update_Unit(UnitClass const & unit, double now)
	{
		Prune_Tracks(now);
		UnitTrack & tr = _Tracks[unit.ID];
		if (tr.Object != &unit) {
			tr = UnitTrack{};
			tr.Object = &unit;
		}
		if (tr.LastClock >= 0.0 && std::fabs(now - tr.LastClock) < 1.0e-5) {
			return(tr);
		}

		Coord coord;
		float heading = 0.0f;
		Draw_Coord_And_Heading(unit, coord, heading);
		HullAxes const axes = Axes_From_Heading(heading);

		float dt = 0.0f;
		if (tr.LastClock >= 0.0 && now > tr.LastClock) {
			dt = static_cast<float>(std::clamp(now - tr.LastClock, 0.0, 0.25));
		}

		// Estimate instantaneous world velocity (leptons per game tick) and yaw turn rate (rad/s).
		if (dt > 1.0e-4f && tr.LastCoord != COORD_NONE) {
			float const inv_ticks = 1.0f / (dt * static_cast<float>(TICKS_PER_SECOND));
			float const vx = static_cast<float>(coord.X - tr.LastCoord.X) * inv_ticks;
			float const vy = static_cast<float>(coord.Y - tr.LastCoord.Y) * inv_ticks;
			float const blend = 1.0f - std::exp(-dt / 0.09f);
			tr.VelWorld.X += (vx - tr.VelWorld.X) * blend;
			tr.VelWorld.Y += (vy - tr.VelWorld.Y) * blend;
			tr.SpeedLpt = std::sqrt(tr.VelWorld.X * tr.VelWorld.X + tr.VelWorld.Y * tr.VelWorld.Y);
			float const d_head = Wrap_Angle_Delta(heading, tr.LastHeading);
			float const inst_turn = d_head / dt;
			tr.TurnRate += (inst_turn - tr.TurnRate) * blend;
		} else if (!tr.Trans.Initialized) {
			tr.VelWorld = Vec2{ 0.0f, 0.0f };
			tr.SpeedLpt = 0.0f;
			tr.TurnRate = 0.0f;
		}

		bool const allowed = Allowed_In_Water(unit);
		HullSamples samples;
		if (allowed) {
			HullSamplePoints const pts = Sample_Points(Vec2{ static_cast<float>(coord.X), static_cast<float>(coord.Y) }, axes);
			samples.Center = Sample_Point_Wetness(static_cast<int>(std::lround(pts.Center.X)), static_cast<int>(std::lround(pts.Center.Y)));
			samples.Bow = Sample_Point_Wetness(static_cast<int>(std::lround(pts.Bow.X)), static_cast<int>(std::lround(pts.Bow.Y)));
			samples.Stern = Sample_Point_Wetness(static_cast<int>(std::lround(pts.Stern.X)), static_cast<int>(std::lround(pts.Stern.Y)));
			samples.Starboard = Sample_Point_Wetness(static_cast<int>(std::lround(pts.Starboard.X)), static_cast<int>(std::lround(pts.Starboard.Y)));
			samples.Port = Sample_Point_Wetness(static_cast<int>(std::lround(pts.Port.X)), static_cast<int>(std::lround(pts.Port.Y)));
		}

		float forward_sign = unit.IsReverseDriving ? -1.0f : 1.0f;
		if (tr.SpeedLpt > 0.5f) {
			float const dot_fwd = tr.VelWorld.X * axes.Forward.X + tr.VelWorld.Y * axes.Forward.Y;
			if (std::fabs(dot_fwd) > 0.2f * tr.SpeedLpt) {
				forward_sign = (dot_fwd < 0.0f) ? -1.0f : 1.0f;
			}
		}

		Step_Transition(tr.Trans, samples, dt, tr.SpeedLpt, forward_sign, allowed);
		tr.LastSamples = samples;
		tr.LastAxes = axes;
		tr.LastCoord = coord;
		tr.LastHeading = heading;
		tr.LastClock = now;
		return(tr);
	}


	bool Visible_Coord(Coord const & at)
	{
		if (TacticalMap == nullptr || !Map.In_Radar(at.As_Cell())) {
			return(false);
		}
		if (Debug_Map) {
			return(true);
		}
		return(!Map.Is_Shrouded_Apparent(at) && !Map.Is_Fogged_Apparent(at));
	}


	void Project_World(Coord const & at, float & sx, float & sy)
	{
		Point2D p(0, 0);
		TacticalMap->Coord_To_Pixel(at, p);
		sx = static_cast<float>(p.X);
		sy = static_cast<float>(p.Y);
	}


	// Matches shaderfx.cpp Depth() and Ground_Depth() conventions for vs_cfx.sc.
	float Cfx_Depth(Coord const & at, float bias)
	{
		return(-static_cast<float>(Tactical::Z_Lepton_To_Pixel(at.Z)) - bias);
	}


	float Cfx_Ground_Depth(Coord const & at, float margin)
	{
		Cell const cell = at.As_Cell();
		Coord g = at;
		g.Z = Map.Get_Height_GL(at);
		float x = 0.0f;
		float y = 0.0f;
		Project_World(g, x, y);
		int stored = 0;
		if (GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(x), static_cast<int>(y), &stored)) {
			return(static_cast<float>(stored) - (32768.0f - std::floor(y)) - margin);
		}
		return(Cfx_Depth(g, margin));
	}


	// Converts a world-space horizontal vector (wx, wy) to an isometric screen vector (dx, dy) in pixels per lepton.
	void World_Dir_To_Screen(Vec2 w, float & sx, float & sy)
	{
		// TS isometric projection: screen X ~ (wx - wy), screen Y ~ 0.5 * (wx + wy).
		float const dx = w.X - w.Y;
		float const dy = 0.5f * (w.X + w.Y);
		float const len = std::sqrt(dx * dx + dy * dy);
		if (len > 1.0e-4f) {
			sx = dx / len;
			sy = dy / len;
		} else {
			sx = 0.0f;
			sy = -1.0f;
		}
	}


	void Emit_Jet_Effects(UnitClass const & unit, UnitTrack & tr, FaceJet const & jet, SplashRegime regime, float now)
	{
		Coord origin = tr.LastCoord;
		origin.X += static_cast<int>(std::lround(jet.WorldOffset.X));
		origin.Y += static_cast<int>(std::lround(jet.WorldOffset.Y));
		origin.Z = Map.Get_Height_GL(origin);

		uint32_t const seq = ++tr.EmitSeq;
		uint32_t const key = static_cast<uint32_t>(unit.ID) * 1664525u ^ seq * 1013904223u ^ static_cast<uint32_t>(jet.Face) * 2654435761u;
		float const h0 = ShaderFX::Hash(key, 11u);
		float const h1 = ShaderFX::Hash(key, 23u);
		float const h2 = ShaderFX::Hash(key, 37u);

		// 1. Directional leaning splash plume anchored at the hull face edge.
		if (regime != REGIME_SHED) {
			SplashPlume & pl = _Plumes[_PlumeHead];
			_PlumeHead = (_PlumeHead + 1) % PLUME_POOL;
			pl.Used = true;
			pl.Origin = origin;
			pl.ThrowDir = jet.ThrowDir;
			pl.Birth = now;
			pl.Life = (regime == REGIME_ENTRY ? 0.38f : (regime == REGIME_EXIT ? 0.36f : 0.28f)) * (0.85f + 0.30f * h0);
			pl.Scale = std::clamp(0.42f + 0.44f * jet.Intensity, 0.34f, 1.05f) * (0.88f + 0.24f * h1);
			pl.Upward = jet.Upward;
			pl.Spread = jet.Spread;
			pl.Alpha = std::clamp((regime == REGIME_CRUISE ? 0.34f : (regime == REGIME_EXIT ? 0.44f : 0.48f)) * std::min(jet.Intensity, 1.10f), 0.14f, 0.54f);
			pl.Seed = h2;
			pl.Cascade = jet.Cascade;
		}

		// 2. Ballistic water droplet packets launched along the face's outward throw vector + hull momentum.
		int const drop_count = (regime == REGIME_ENTRY || regime == REGIME_EXIT) ? 2 : 1;
		for (int d = 0; d < drop_count; ++d) {
			float const dh0 = ShaderFX::Hash(key, 53u + static_cast<uint32_t>(d * 17));
			float const dh1 = ShaderFX::Hash(key, 71u + static_cast<uint32_t>(d * 19));
			float const dh2 = ShaderFX::Hash(key, 89u + static_cast<uint32_t>(d * 23));

			float const fan_jitter = (dh0 - 0.5f) * 0.62f * jet.Spread;
			Vec2 const dir = Rotate_World(jet.ThrowDir, fan_jitter);
			float const launch_horiz = (jet.Cascade ? 85.0f : 155.0f) * (0.55f + 0.60f * jet.Intensity) * (0.75f + 0.50f * dh1);
			float const launch_z = (jet.Cascade ? 52.0f : 132.0f) * jet.Upward * (0.60f + 0.50f * jet.Intensity) * (0.80f + 0.40f * dh2);

			SplashDrop & dr = _Drops[_DropHead];
			_DropHead = (_DropHead + 1) % DROP_POOL;
			dr.Used = true;
			dr.Origin = origin;
			dr.Origin.Z += jet.Cascade ? 18 : 5;
			dr.Vx = dir.X * launch_horiz + tr.VelWorld.X * (static_cast<float>(TICKS_PER_SECOND) * 0.35f);
			dr.Vy = dir.Y * launch_horiz + tr.VelWorld.Y * (static_cast<float>(TICKS_PER_SECOND) * 0.35f);
			dr.Vz = launch_z;
			dr.Birth = now;
			dr.Life = (jet.Cascade ? 0.34f : 0.48f) * (0.82f + 0.36f * dh1);
			dr.RadiusPx = (jet.Cascade ? 3.8f : 5.2f) * std::clamp(0.65f + 0.40f * jet.Intensity, 0.55f, 1.15f);
			dr.Alpha = std::clamp((regime == REGIME_SHED ? 0.38f : 0.56f) * std::min(jet.Intensity, 1.1f), 0.14f, 0.62f);
			dr.Seed = dh0;
			dr.Mist = false;
		}

		// 3. Soft sea-spray mist cloud on energetic entry/exit face impacts.
		if ((regime == REGIME_ENTRY || regime == REGIME_EXIT) && jet.Intensity > 0.55f && h1 > 0.48f) {
			SplashDrop & ms = _Drops[_DropHead];
			_DropHead = (_DropHead + 1) % DROP_POOL;
			ms.Used = true;
			ms.Origin = origin;
			ms.Origin.Z += 12;
			ms.Vx = jet.ThrowDir.X * (65.0f + 45.0f * jet.Intensity);
			ms.Vy = jet.ThrowDir.Y * (65.0f + 45.0f * jet.Intensity);
			ms.Vz = 45.0f * jet.Upward;
			ms.Birth = now;
			ms.Life = 0.52f + 0.20f * h0;
			ms.RadiusPx = 7.8f * std::clamp(0.65f + 0.40f * jet.Intensity, 0.60f, 1.20f);
			ms.Alpha = std::clamp(0.20f * jet.Intensity, 0.08f, 0.26f);
			ms.Seed = h2;
			ms.Mist = true;
		}
	}


	void Emit_Foam_Wash(UnitClass const & unit, UnitTrack & tr, FaceSplashPlan const & plan, float now)
	{
		Coord origin = tr.LastCoord;
		origin.X += static_cast<int>(std::lround(plan.FoamOffset.X));
		origin.Y += static_cast<int>(std::lround(plan.FoamOffset.Y));
		origin.Z = Map.Get_Height_GL(origin);

		uint32_t const seq = ++tr.EmitSeq;
		uint32_t const key = static_cast<uint32_t>(unit.ID) * 2246822519u ^ seq * 3266489917u;
		float const h0 = ShaderFX::Hash(key, 17u);

		SplashFoam & fm = _Foams[_FoamHead];
		_FoamHead = (_FoamHead + 1) % FOAM_POOL;
		fm.Used = true;
		fm.Origin = origin;
		fm.Axis = Normalize_Or(plan.FoamAxis, tr.LastAxes.Forward);
		fm.DriftLps = (plan.Regime == REGIME_EXIT) ? 95.0f : (plan.Regime == REGIME_ENTRY ? 72.0f : 40.0f);
		fm.Birth = now;
		fm.Life = (plan.Regime == REGIME_CRUISE ? 0.44f : 0.62f) * (0.88f + 0.24f * h0);
		fm.LenPx = 22.0f * plan.FoamLengthScale * (0.75f + 0.30f * plan.FoamStrength);
		fm.WidPx = 15.5f * plan.FoamWidthScale * (0.75f + 0.30f * plan.FoamStrength);
		fm.VCrest = (plan.Regime == REGIME_EXIT) ? 0.40f : 0.85f;
		fm.Alpha = std::clamp(0.56f * plan.FoamStrength, 0.14f, 0.60f);
		fm.Seed = h0;
	}


	// Samples 8 angular sectors around a ground foam quad plus its center so shoreline foam
	// clips cleanly to wet water pixels and never bleeds onto dry sand.
	int Sample_Foam_Water_Mask(Coord const & center, Vec2 const & axis, Vec2 const & perp, float half_len_lpt, float half_wid_lpt)
	{
		int mask = 0;
		if (Sample_Point_Wetness(center.X, center.Y) >= 0.18f) {
			mask |= 256;
		}
		for (int k = 0; k < 8; ++k) {
			float const a = static_cast<float>(k) * (TWO_PI / 8.0f);
			float const ca = std::cos(a);
			float const sa = std::sin(a);
			int const sx = center.X + static_cast<int>(std::lround(axis.X * ca * half_len_lpt + perp.X * sa * half_wid_lpt));
			int const sy = center.Y + static_cast<int>(std::lround(axis.Y * ca * half_len_lpt + perp.Y * sa * half_wid_lpt));
			if (Sample_Point_Wetness(sx, sy) >= 0.18f) {
				mask |= (1 << k);
			}
		}
		return(mask);
	}


	void Draw_Active_Foams(float now, float const shade[3], float water_look)
	{
		for (int i = 0; i < FOAM_POOL; ++i) {
			SplashFoam & fm = _Foams[i];
			if (!fm.Used) {
				continue;
			}
			float const age_s = now - fm.Birth;
			if (age_s < 0.0f || age_s >= fm.Life) {
				fm.Used = false;
				continue;
			}
			if (!GpuCfx_Can_Record(1)) {
				return;
			}
			float const u = age_s / fm.Life;
			Coord at = fm.Origin;
			at.X += static_cast<int>(std::lround(fm.Axis.X * fm.DriftLps * age_s));
			at.Y += static_cast<int>(std::lround(fm.Axis.Y * fm.DriftLps * age_s));
			if (!Visible_Coord(at)) {
				continue;
			}
			Vec2 const perp{ -fm.Axis.Y, fm.Axis.X };
			float const grow = 0.65f + 0.55f * std::sqrt(u);
			float const sample_len_lpt = fm.LenPx * grow * 6.8f;
			float const sample_wid_lpt = fm.WidPx * grow * 6.8f;
			int const water_mask = Sample_Foam_Water_Mask(at, fm.Axis, perp, sample_len_lpt, sample_wid_lpt);
			if (water_mask == 0) {
				continue;
			}

			at.Z = Map.Get_Height_GL(at);
			float cx = 0.0f;
			float cy = 0.0f;
			Project_World(at, cx, cy);

			// Orient the ground-plane foam quad along the hull's exact bow/stern axis in isometric space.
			float const ax_x = (fm.Axis.X - fm.Axis.Y) * 0.70710678f * fm.LenPx * grow;
			float const ax_y = 0.5f * (fm.Axis.X + fm.Axis.Y) * 0.70710678f * fm.LenPx * grow;
			float const px_x = (perp.X - perp.Y) * 0.70710678f * fm.WidPx * grow;
			float const px_y = 0.5f * (perp.X + perp.Y) * 0.70710678f * fm.WidPx * grow;

			float const qx[4] = {
				cx - ax_x - px_x, cx + ax_x - px_x,
				cx + ax_x + px_x, cx - ax_x + px_x
			};
			float const qy[4] = {
				cy - ax_y - px_y, cy + ax_y - px_y,
				cy + ax_y + px_y, cy - ax_y + px_y
			};
			float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			float const ly[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
			float const gz = Cfx_Ground_Depth(at, 4.0f);
			float const qz[4] = {
				gz + (qy[0] - std::floor(cy)),
				gz + (qy[1] - std::floor(cy)),
				gz + (qy[2] - std::floor(cy)),
				gz + (qy[3] - std::floor(cy))
			};

			GpuCfxShape s;
			s.List = GPU_CFX_GROUND;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_BOW_WAVE;
			s.Seed = fm.Seed;
			s.Age = u;
			s.Time = now;
			s.R = 0.72f * shade[0];
			s.G = 0.88f * shade[1];
			s.B = 0.96f * shade[2];
			s.A = std::clamp(fm.Alpha * water_look, 0.0f, 0.80f);
			s.P[0] = fm.VCrest;
			s.P[2] = 1.0f;		// Bank-masked shoreline foam collar & V-crest mode in fs_cfx.sc.
			s.P[3] = static_cast<float>(water_mask) + 0.5f;
			GpuCfx_Quad(s, qx, qy, lx, ly, qz);
		}
	}


	void Draw_Active_Plumes(float now, float const shade[3], float water_look)
	{
		for (int i = 0; i < PLUME_POOL; ++i) {
			SplashPlume & pl = _Plumes[i];
			if (!pl.Used) {
				continue;
			}
			float const age_s = now - pl.Birth;
			if (age_s < 0.0f || age_s >= pl.Life) {
				pl.Used = false;
				continue;
			}
			if (!GpuCfx_Can_Record(1)) {
				return;
			}
			float const u = age_s / pl.Life;
			// Base drifts outward along the face's throw direction as the curling water sheet advances.
			float const drift = (pl.Cascade ? 32.0f : 68.0f) * pl.Scale * age_s;
			Coord base = pl.Origin;
			base.X += static_cast<int>(std::lround(pl.ThrowDir.X * drift));
			base.Y += static_cast<int>(std::lround(pl.ThrowDir.Y * drift));
			if (!Visible_Coord(base)) {
				continue;
			}
			base.Z = Map.Get_Height_GL(base);

			float bx = 0.0f;
			float by = 0.0f;
			Project_World(base, bx, by);

			float dsx = 0.0f;
			float dsy = 0.0f;
			World_Dir_To_Screen(pl.ThrowDir, dsx, dsy);

			float const half_w = 9.4f * pl.Scale * pl.Spread;
			float const height = std::min((pl.Cascade ? 8.8f : 13.2f) * pl.Scale * pl.Upward, 16.5f);
			// Lean the quad subtly and let GPU_CFX_BOW_WAVE curl the cresting ribbon outward along dsx.
			float const lean = (pl.Cascade ? 0.28f : 0.38f) * (0.45f + 0.55f * u);
			float const top_x = bx + dsx * height * lean;
			float const top_y = by - height + dsy * height * (lean * 0.40f) + (pl.Cascade ? 4.0f * u * u : 0.0f);

			float const base_y = by + 2.0f;
			// Match GpuCfx_Upright CW winding: top-left, top-right, bottom-right, bottom-left.
			float const qx[4] = {
				top_x - half_w * 1.18f, top_x + half_w * 1.18f,
				bx + half_w, bx - half_w
			};
			float const qy[4] = {
				top_y, top_y,
				base_y, base_y
			};
			float const lx[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			float const ly[4] = { 1.0f, 1.0f, 0.0f, 0.0f };

			// Whole curling sheet sorts cleanly at its hull-face base row: near-side in front, far-side behind.
			float const z_base = Cfx_Depth(base, 7.0f);
			float const z_top = z_base - (base_y - top_y);
			float const qz[4] = { z_top, z_top, z_base, z_base };

			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = GPU_CFX_BOW_WAVE;
			s.Seed = pl.Seed;
			s.Age = u;
			s.Time = now;
			s.R = 0.68f * shade[0];
			s.G = 0.85f * shade[1];
			s.B = 0.94f * shade[2];
			s.A = std::clamp(pl.Alpha * 1.15f * water_look, 0.0f, 0.70f);
			s.P[0] = std::max(pl.Scale, 0.55f);
			s.P[1] = pl.Cascade ? 1.0f : 0.0f;
			s.P[2] = 0.0f;		// Curling bow-wave spray sheet mode in fs_cfx.sc.
			s.P[3] = std::clamp(dsx * 0.85f, -0.85f, 0.85f);
			GpuCfx_Quad(s, qx, qy, lx, ly, qz);
		}
	}


	void Draw_Active_Drops(float now, float const shade[3], float water_look)
	{
		float wind_e = 0.0f;
		float wind_n = 0.0f;
		IonStormClass::Render_Wind(wind_e, wind_n);

		for (int i = 0; i < DROP_POOL; ++i) {
			SplashDrop & dr = _Drops[i];
			if (!dr.Used) {
				continue;
			}
			float const age_s = now - dr.Birth;
			if (age_s < 0.0f || age_s >= dr.Life) {
				dr.Used = false;
				continue;
			}
			if (!GpuCfx_Can_Record(1)) {
				return;
			}
			float const u = age_s / dr.Life;
			float const drag = dr.Mist ? 2.4f : 1.1f;
			float const travel_t = (1.0f - std::exp(-drag * age_s)) / drag;
			float const g = dr.Mist ? 110.0f : GRAVITY_LPS2;

			Coord at = dr.Origin;
			at.X += static_cast<int>(std::lround(dr.Vx * travel_t + wind_e * 28.0f * age_s));
			at.Y += static_cast<int>(std::lround(dr.Vy * travel_t - wind_n * 28.0f * age_s));
			int const ground_z = Map.In_Radar(at.As_Cell()) ? Map.Get_Height_GL(at) : dr.Origin.Z;
			float const dz = dr.Vz * age_s - 0.5f * g * age_s * age_s;
			at.Z = std::max(ground_z, dr.Origin.Z + static_cast<int>(std::lround(dz)));
			if (!Visible_Coord(at)) {
				continue;
			}

			float px = 0.0f;
			float py = 0.0f;
			Project_World(at, px, py);

			float const env = Smoothstep(0.0f, 0.10f, u) * (1.0f - Smoothstep(0.55f, 1.0f, u));
			float const rad = dr.RadiusPx * (dr.Mist ? (0.65f + 0.80f * u) : (0.75f + 0.45f * u));

			GpuCfxShape s;
			s.List = GPU_CFX_WORLD;
			s.Blend = GPU_CFX_ALPHA;
			s.Kind = dr.Mist ? GPU_CFX_PUFF : GPU_CFX_SPRAY;
			s.Seed = dr.Seed;
			s.Age = u;
			s.Time = now;
			s.R = 0.88f * shade[0];
			s.G = 0.95f * shade[1];
			s.B = 1.00f * shade[2];
			s.A = std::clamp(dr.Alpha * env * water_look, 0.0f, 0.88f);
			s.P[0] = rad;
			s.P[2] = dr.Mist ? 0.52f : 0.70f;
			s.Upright = true;
			GpuCfx_Box(s, px + 0.5f, py + 0.5f, rad, rad * (dr.Mist ? 0.78f : 0.85f), Cfx_Depth(at, 6.0f));
		}
	}

}	// namespace


bool AmphibFX::Is_Amphibious(UnitClass const & unit)
{
	return(unit.Class != nullptr && unit.Class->Speed == SPEED_AMPHIBIOUS);
}


void AmphibFX::Pose(UnitClass const & unit, IdleAnim::DrawPose & pose, float & offset_z_vox, bool & use_water_hull)
{
	offset_z_vox = 0.0f;
	bool const has_water = Has_Water_Hull(unit);
	bool const classic_water = has_water
		&& !unit.IsInTransport
		&& !unit.IsInLimbo
		&& Map[unit.Get_Coord()].Land_Type() == LAND_WATER
		&& !unit.IsOnBridge
		&& unit.HeightAGL < LEVEL_LEPTON_H;
	use_water_hull = classic_water;

	if (!Is_Amphibious(unit)) {
		return;
	}

	double const now = RenderInterp::Game_Seconds();
	UnitTrack & tr = Update_Unit(unit, now);
	float const draft = Draft_Vox_For(*unit.Class);
	float const seed = ShaderFX::Hash(static_cast<unsigned>(unit.ID), 73u);
	HullPose const hp = Evaluate_Pose(
		tr.Trans,
		tr.LastSamples,
		static_cast<float>(now),
		seed,
		tr.SpeedLpt,
		tr.TurnRate,
		draft,
		has_water);

	use_water_hull = hp.UseWaterHull;
	if (!hp.Active) {
		return;
	}

	pose.Active = true;
	pose.Rotates = true;
	pose.Pitch += hp.PitchRad;
	pose.Roll += hp.RollRad;
	offset_z_vox = hp.OffsetZVox;
}


void AmphibFX::Waterline_Params(
	UnitClass const & unit,
	Coord const & where,
	float fine_depth,
	float & out_line_px,
	float & out_clip_px,
	bool & out_clip_on,
	float & out_wet_sheen)
{
	out_line_px = Waterline::Line_Px(fine_depth, Waterline::DRAFT_PX, 1.0f);
	out_clip_px = 0.0f;
	out_clip_on = false;
	out_wet_sheen = 0.0f;
	if (!Is_Amphibious(unit)) {
		return;
	}
	(void)where;
	double const now = RenderInterp::Game_Seconds();
	UnitTrack & tr = Update_Unit(unit, now);
	if (tr.Trans.Submersion <= 0.02f && tr.Trans.WetCarry <= 0.01f) {
		return;
	}
	float const draft = Draft_Vox_For(*unit.Class);
	float const seed = ShaderFX::Hash(static_cast<unsigned>(unit.ID), 73u);
	HullPose const hp = Evaluate_Pose(
		tr.Trans,
		tr.LastSamples,
		static_cast<float>(now),
		seed,
		tr.SpeedLpt,
		tr.TurnRate,
		draft,
		Has_Water_Hull(unit));
	out_line_px = std::max(out_line_px, hp.WaterlinePx);
	out_clip_px = hp.WaterClipPx;
	out_clip_on = hp.WaterClipOn;
	out_wet_sheen = hp.WetSheen;
}


float AmphibFX::Wake_Factor(UnitClass const & unit)
{
	if (!Is_Amphibious(unit)) {
		return(1.0f);
	}
	double const now = RenderInterp::Game_Seconds();
	UnitTrack & tr = Update_Unit(unit, now);
	return(AmphibFXMath::Wake_Factor(tr.Trans));
}


bool AmphibFX::Suppress_Dry_Dust(UnitClass const & unit)
{
	if (!Is_Amphibious(unit)) {
		return(false);
	}
	auto const it = _Tracks.find(unit.ID);
	if (it == _Tracks.end() || it->second.Object != &unit || !it->second.Trans.Initialized) {
		return(false);
	}
	return(it->second.Trans.Submersion > 0.35f || it->second.Trans.WetCarry > 0.45f);
}


void AmphibFX::Draw_Splashes(float now)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr) {
		return;
	}
	float const water_look = std::min(Dev_Look(DEVLOOK_WATER), 1.5f);
	if (water_look <= 0.01f) {
		return;
	}

	double const clock_now = RenderInterp::Game_Seconds();
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const * u = Units[i];
		if (u == nullptr || !Is_Amphibious(*u) || !u->IsActive || u->IsInLimbo || u->IsSinking || u->IsInTransport) {
			continue;
		}
		if (u->Cloak != UNCLOAKED) {
			continue;
		}
		if (MainWindow && !Debug_Map && const_cast<UnitClass *>(u)->Visual_Character() == VISUAL_HIDDEN) {
			continue;
		}

		UnitTrack & tr = Update_Unit(*u, clock_now);
		if (!Visible_Coord(tr.LastCoord)) {
			continue;
		}

		bool const allowed = Allowed_In_Water(*u);
		FaceSplashPlan const plan = Compute_Face_Splash(
			tr.Trans,
			tr.LastSamples,
			tr.LastAxes,
			tr.VelWorld,
			tr.SpeedLpt,
			tr.TurnRate,
			allowed);
		if (plan.Regime == REGIME_NONE) {
			continue;
		}

		double const jet_cadence = (plan.Regime == REGIME_ENTRY) ? 0.115
			: (plan.Regime == REGIME_EXIT ? 0.130 : (plan.Regime == REGIME_CRUISE ? 0.175 : 0.135));
		if (tr.LastEmitClock < 0.0 || clock_now < tr.LastEmitClock || (clock_now - tr.LastEmitClock) >= jet_cadence) {
			tr.LastEmitClock = clock_now;
			for (int j = 0; j < plan.Count; ++j) {
				Emit_Jet_Effects(*u, tr, plan.Jets[j], plan.Regime, now);
			}
		}

		double const foam_cadence = (plan.Regime == REGIME_CRUISE) ? 0.22 : 0.135;
		if (plan.FoamStrength > 0.12f
			&& (tr.LastFoamClock < 0.0 || clock_now < tr.LastFoamClock || (clock_now - tr.LastFoamClock) >= foam_cadence)) {
			tr.LastFoamClock = clock_now;
			Emit_Foam_Wash(*u, tr, plan, now);
		}
	}

	// Water foam and spray share the world's night lighting so splashes never glow brightly at night.
	float tint[3];
	float shade[3];
	IonStormClass::Render_Night_Tint(tint);
	NightShade::Scale(IonStormClass::Render_Night_Headroom(false), tint, shade);
	for (int c = 0; c < 3; ++c) {
		shade[c] = std::clamp(0.28f + 0.72f * shade[c], 0.25f, 1.15f);
	}

	Draw_Active_Foams(now, shade, water_look);
	Draw_Active_Plumes(now, shade, water_look);
	Draw_Active_Drops(now, shade, water_look);
}


void AmphibFX::Clear(void)
{
	_Tracks.clear();
	_DraftCache.clear();
	_LastPruneClock = -1.0;
	for (int i = 0; i < PLUME_POOL; ++i) {
		_Plumes[i].Used = false;
	}
	for (int i = 0; i < DROP_POOL; ++i) {
		_Drops[i].Used = false;
	}
	for (int i = 0; i < FOAM_POOL; ++i) {
		_Foams[i].Used = false;
	}
	_PlumeHead = 0;
	_DropHead = 0;
	_FoamHead = 0;
}
